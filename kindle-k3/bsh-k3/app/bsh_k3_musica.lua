--[[--
BSH - K3: música de la carpeta music/ del Kindle. Controla el motor (bsh_k3_musica_motor, un
proceso aparte con GStreamer) y lleva la lista, el orden, repetir, aleatorio, el temporizador de
apagado y lo último que sonó. Las pantallas (bsh_k3_reproductor) solo leen y piden.

    local Musica = require("bsh_k3_musica")
    Musica.canciones()          lista de music/: { {ruta, nombre, titulo, tam}, … } en orden alfabético
    Musica.reproducir(i, desde) Musica.alternar()  Musica.siguiente()  Musica.anterior()
    Musica.mover(s)  Musica.ir(s)  Musica.volumen(v)  Musica.detener()  Musica.cerrar()
    Musica.estado()             { estado, pos, dur, … } tal como lo escribe el motor
    Musica.escuchar(f)          f(cambio) cuando cambia algo («pista», «estado», «pos», «ajustes»)

El motor recibe órdenes por una FIFO y escribe su estado en un archivo; aquí se lee cada segundo
mientras suena. Al acabar una canción se pasa a la siguiente. Mientras suena, el Kindle no se
duerme (se le avisa cada 4 minutos, como hace bsh_dispositivo).
--]]--

-- Este código corre una vez por segundo y no necesita el JIT. Así no llena la memoria de trazas
-- de LuaJIT, que en el K3 hace falta para pintar la pantalla (se pinta en Lua, píxel a píxel).
if jit then jit.off(true, true) end

local Device = require("device")
local UIManager = require("ui/uimanager")
local logger = require("logger")

math.randomseed(os.time())

-- FFI (FIFO del motor, pid) y la cabecera MP3 se cargan al usarlos: así el panel lateral puede
-- preguntar el texto de su fila sin cargar nada más
local C
local function sistema()
    if not C then
        local ffi = require("ffi")
        require("ffi/posix_h")
        C = ffi.C
    end
    return C
end

local Musica = {
    CARPETA = "/mnt/us/music",
    DIR = "/tmp/bsh_musica",
    REPETIR = { "todo", "una", "no" },
}

local AJUSTE = "bsh_musica"            -- { vol, repetir, aleatorio, ultimo = { ruta, pos } }
local AJUSTE_DUR = "bsh_musica_duraciones" -- { ["nombre|tamaño"] = segundos }

local lista = nil      -- canciones de music/
local orden = nil      -- índices de lista en el orden de reproducción (aleatorio o no)
local paso = 0         -- posición actual dentro de orden
local actual = nil     -- índice en lista de la canción actual
local emisora = nil    -- índice en Musica.EMISORAS de la emisora puesta (nil: música local)
local E = { estado = "detenido", pos = 0, dur = 0 }
local oyentes = {}
local pendientes = {}  -- órdenes que esperan a que el motor arranque
local arrancando = false
local fin_atendido = nil
local errores_seguidos = 0
local marca = 0        -- id de la última canción pedida: el estado del motor la repite
local apagado = nil    -- { hora = os.time() en que se pausa, tarea }
local ultimo_t1 = 0
local ultimo_guardado = 0

---------------------------------------------------------------- ajustes

local function ajustes()
    Musica._aj = Musica._aj or G_reader_settings:readSetting(AJUSTE) or {}
    local a = Musica._aj
    a.vol = a.vol or 100
    a.repetir = a.repetir or "todo"
    return a
end

local function guardarAjustes()
    G_reader_settings:saveSetting(AJUSTE, ajustes())
end

local function avisar(cambio)
    for f in pairs(oyentes) do
        local ok, err = pcall(f, cambio)
        if not ok then logger.warn("[BSH-K3] música, oyente:", err) end
    end
    -- la insignia de la barra (♪ ▶ / ♪ ‖) de la pantalla de arriba
    if cambio == "estado" or cambio == "pista" then
        local top = UIManager:getNthTopWidget()
        if top and top.actualizarEstado then top:actualizarEstado() end
    end
end

function Musica.escuchar(f) oyentes[f] = true end
function Musica.olvidar(f) oyentes[f] = nil end

---------------------------------------------------------------- canciones

local function tituloDe(nombre)
    local t = nombre:gsub("%.[^%.]+$", "")
    -- «01 Joy to the World» → «Joy to the World» (el número de pista de muchos discos)
    local sin = t:gsub("^%d+%s*[%-%._]?%s+", "")
    if sin ~= "" then t = sin end
    return t
end

--- Canciones de music/ (MP3), en orden alfabético. Se relee con refrescar.
function Musica.canciones(refrescar)
    if lista and not refrescar then return lista end
    local lfs = require("libs/libkoreader-lfs")
    local nuevas = {}
    local ok = pcall(function()
        for nombre in lfs.dir(Musica.CARPETA) do
            if nombre:lower():match("%.mp3$") and nombre:sub(1, 1) ~= "." then
                local ruta = Musica.CARPETA .. "/" .. nombre
                local attr = lfs.attributes(ruta)
                if attr and attr.mode == "file" then
                    nuevas[#nuevas + 1] = { ruta = ruta, nombre = nombre, titulo = tituloDe(nombre), tam = attr.size }
                end
            end
        end
    end)
    if not ok then nuevas = {} end
    table.sort(nuevas, function(a, b) return a.nombre:lower() < b.nombre:lower() end)
    local function firma(l)
        local t = {}
        for i, c in ipairs(l) do t[i] = c.nombre end
        return table.concat(t, "\n")
    end
    if lista and firma(lista) == firma(nuevas) then return lista end -- no cambió nada
    -- conservar la canción actual aunque cambie su posición en la lista
    local ruta_actual = actual and lista and lista[actual] and lista[actual].ruta
    lista = nuevas
    actual = nil
    for i, c in ipairs(lista) do
        if c.ruta == ruta_actual then actual = i end
    end
    orden = nil
    if actual then
        orden = {}
        for i = 1, #lista do orden[i] = i end
        paso = actual
    end
    return lista
end

local duraciones = nil

--- Duración en segundos (de la cabecera; se recuerda por nombre y tamaño).
function Musica.duracion(c)
    duraciones = duraciones or G_reader_settings:readSetting(AJUSTE_DUR) or {}
    local clave = c.nombre .. "|" .. tostring(c.tam)
    if not duraciones[clave] then
        local info = require("bsh_k3_mp3").analizar(c.ruta)
        duraciones[clave] = info and math.floor(info.dur + 0.5) or 0
        Musica._dur_cambio = true
    end
    return duraciones[clave]
end

--- Suma de las duraciones ya conocidas y si se conocen todas.
function Musica.total()
    local t, todas = 0, true
    duraciones = duraciones or G_reader_settings:readSetting(AJUSTE_DUR) or {}
    for _, c in ipairs(Musica.canciones()) do
        local d = duraciones[c.nombre .. "|" .. tostring(c.tam)]
        if d then t = t + d else todas = false end
    end
    return t, todas
end

function Musica.guardarDuraciones()
    if Musica._dur_cambio and duraciones then
        G_reader_settings:saveSetting(AJUSTE_DUR, duraciones)
        Musica._dur_cambio = false
    end
end

---------------------------------------------------------------- motor

local function rutaFifo() return Musica.DIR .. "/ordenes" end

local function escribirFifo(linea)
    local S = sistema()
    local fd = S.open(rutaFifo(), require("bit").bor(S.O_WRONLY, S.O_NONBLOCK))
    if fd < 0 then return false end -- sin lector: el motor no está corriendo
    local s = linea .. "\n"
    S.write(fd, s, #s)
    S.close(fd)
    return true
end

local function vaciarPendientes()
    while #pendientes > 0 do
        if not escribirFifo(pendientes[1]) then return false end
        table.remove(pendientes, 1)
    end
    return true
end

local latido -- adelante

local function arrancarMotor()
    if arrancando then return end
    arrancando = true
    os.execute("mkdir -p " .. Musica.DIR .. " && rm -f " .. Musica.DIR .. "/estado")
    local lfs = require("libs/libkoreader-lfs")
    local base = lfs.currentdir()
    -- el registro va a la carpeta de la app (bsh-k3/musica.log): /tmp se borra al reiniciar
    local cmd = string.format("cd '%s' && ./luajit app/bsh_k3_musica_motor.lua %s %d > '%s/musica.log' 2>&1 &",
        base, Musica.DIR, sistema().getpid(), base)
    logger.info("[BSH-K3] música: arrancando el motor")
    os.execute(cmd)
    local intentos = 0
    local function esperar()
        intentos = intentos + 1
        if vaciarPendientes() then
            arrancando = false
            UIManager:unschedule(latido)
            UIManager:scheduleIn(0.5, latido)
            return
        end
        if intentos > 50 then -- 10 s
            arrancando = false
            pendientes = {}
            E.estado, E.error = "error", "el motor de audio no arrancó"
            avisar("estado")
            return
        end
        UIManager:scheduleIn(0.2, esperar)
    end
    UIManager:scheduleIn(0.3, esperar)
end

local function enviar(linea)
    if #pendientes == 0 and escribirFifo(linea) then
        UIManager:unschedule(latido)
        UIManager:scheduleIn(0.3, latido)
        return
    end
    pendientes[#pendientes + 1] = linea
    arrancarMotor()
end

local function leerEstado()
    local f = io.open(Musica.DIR .. "/estado", "r")
    if not f then return nil end
    local e = {}
    for linea in f:lines() do
        local k, v = linea:match("^([^=]+)=(.*)$")
        if k then e[k] = v end
    end
    f:close()
    e.pos = tonumber(e.pos) or 0
    e.dur = tonumber(e.dur) or 0
    e.vol = tonumber(e.vol) or 100
    e.n = tonumber(e.n) or 0
    return e
end

---------------------------------------------------------------- orden de reproducción

local function hacerOrden(empezar_en)
    local n = #Musica.canciones()
    orden = {}
    for i = 1, n do orden[i] = i end
    if ajustes().aleatorio then
        for i = n, 2, -1 do
            local j = math.random(i)
            orden[i], orden[j] = orden[j], orden[i]
        end
        -- la canción elegida va primero
        for i, v in ipairs(orden) do
            if v == empezar_en then
                orden[1], orden[i] = orden[i], orden[1]
                break
            end
        end
        paso = 1
    else
        paso = empezar_en or 1
    end
end

function Musica.actual()
    return actual and Musica.canciones()[actual], actual
end

--- Las n canciones que siguen a la actual.
function Musica.proximas(n)
    local res = {}
    local l = Musica.canciones()
    if not orden or #l == 0 then return res end
    local p = paso
    for _ = 1, n do
        p = p + 1
        if p > #orden then
            if ajustes().repetir ~= "todo" then break end
            p = 1
        end
        if orden[p] == actual then break end
        res[#res + 1] = { indice = orden[p], cancion = l[orden[p]] }
    end
    return res
end

---------------------------------------------------------------- acciones

---------------------------------------------------------------- radio por internet
-- Emisoras sugeridas, todas probadas en el Kindle 3 (las mismas del plugin K3 Audio Player).
-- Direcciones http:// simples: el curl del K3 (OpenSSL 0.9.8) no abre HTTPS moderno. codec: lo que
-- lleva el stream (todas mandan AAC en tramas ADTS).
-- cortes: streams HE-AAC (todos los de BBN, en cualquier idioma): el decodificador AAC del K3 se cae
-- con ellos de vez en cuando (cada 1-2 min en las pruebas); el motor lo vuelve a lanzar, con unos
-- segundos de silencio.
-- Más adelante: emisoras añadidas por el usuario, con una comprobación de que el K3 puede decodificarlas.
Musica.EMISORAS = {
    { nombre = "BBN Radio Español", info = "Bible Broadcasting Network · HE-AAC 64 kbps", codec = "aac",
      url = "http://streams.radiomast.io/475ebed1-595e-4717-b888-64fe8fc6b09f", cortes = true },
    { nombre = "BBN Radio English", info = "Bible Broadcasting Network · HE-AAC 64 kbps", codec = "aac",
      url = "http://streams.radiomast.io/844b0a81-f4b9-485e-adaa-aab8d3ea9f7f", cortes = true },
    { nombre = "Abiding Radio · Instrumental", info = "AAC 128 kbps", codec = "aac",
      url = "http://streams.abidingradio.com:7800/instrumental" },
    { nombre = "Abiding Radio · Sacred", info = "AAC 128 kbps", codec = "aac",
      url = "http://streams.abidingradio.com:7820/sacred" },
    { nombre = "Abiding Radio · Bluegrass Hymns", info = "AAC 128 kbps", codec = "aac",
      url = "http://streams.abidingradio.com:7840/bluegrass" },
    { nombre = "Abiding Radio · Quiet Meditations", info = "AAC 128 kbps", codec = "aac",
      url = "http://streams.abidingradio.com:7850/quiet" },
    { nombre = "Abiding Radio · Kids", info = "AAC 128 kbps", codec = "aac",
      url = "http://streams.abidingradio.com:7810/kids" },
    { nombre = "Abiding Radio · Seasonal", info = "AAC 128 kbps", codec = "aac",
      url = "http://streams.abidingradio.com:7830/seasonal" },
}

--- La emisora puesta (tabla e índice), o nil si suena la música local (o nada).
function Musica.emisora()
    return emisora and Musica.EMISORAS[emisora], emisora
end

--- La última emisora escuchada (índice), para que «Radio por internet» empiece ahí.
function Musica.ultimaEmisora()
    local i = ajustes().ultima_emisora
    return Musica.EMISORAS[i or 0] and i or 1
end

--- Sintoniza la emisora i. Reemplaza a la música local (el K3 suena una cosa a la vez).
function Musica.reproducirEmisora(i)
    local em = Musica.EMISORAS[i]
    if not em then return end
    Musica.recordarPosicion(true)
    actual = nil
    emisora = i
    fin_atendido = nil
    local a = ajustes()
    a.ultima_emisora = i
    guardarAjustes()
    E = { estado = "conectando", pos = 0, dur = 0, archivo = em.url }
    marca = marca + 1
    enviar("vol " .. a.vol)
    enviar("marca " .. marca)
    enviar("radio " .. em.codec .. " " .. em.url)
    avisar("pista")
end

---------------------------------------------------------------- música local

--- Reproduce la canción i de la lista (desde el segundo «desde»).
function Musica.reproducir(i, desde)
    local l = Musica.canciones()
    local c = l[i]
    if not c then return end
    emisora = nil
    if not orden or #orden ~= #l then
        hacerOrden(i)
    else
        paso = nil
        for p, v in ipairs(orden) do
            if v == i then paso = p end
        end
        if not paso then hacerOrden(i) end
    end
    actual = i
    fin_atendido = nil
    local a = ajustes()
    E = { estado = "reproduciendo", pos = desde or 0, dur = 0, archivo = c.ruta }
    a.ultimo = { ruta = c.ruta, pos = desde or 0 }
    guardarAjustes()
    marca = marca + 1
    enviar("vol " .. a.vol)
    enviar("marca " .. marca)
    if desde and desde > 0 then
        enviar(string.format("desde %d %s", desde, c.ruta))
    else
        enviar("play " .. c.ruta)
    end
    avisar("pista")
end

--- La última canción que sonó y su posición, si sigue en music/.
function Musica.ultima()
    local u = ajustes().ultimo
    if not u then return nil end
    for i, c in ipairs(Musica.canciones()) do
        if c.ruta == u.ruta then return i, u.pos or 0, c end
    end
end

function Musica.continuar()
    local i, pos = Musica.ultima()
    if i then Musica.reproducir(i, pos) end
end

function Musica.activa()
    return (actual ~= nil and (E.estado == "reproduciendo" or E.estado == "pausa"))
        or (emisora ~= nil and (E.estado == "reproduciendo" or E.estado == "pausa" or E.estado == "conectando"))
end

function Musica.sonando()
    return (actual ~= nil and E.estado == "reproduciendo")
        or (emisora ~= nil and (E.estado == "reproduciendo" or E.estado == "conectando"))
end

function Musica.estado() return E end

function Musica.alternar()
    if emisora then
        -- en vivo: la pausa corta el stream; al seguir se vuelve a conectar (sigue en el presente)
        if E.estado == "reproduciendo" or E.estado == "conectando" then
            E.estado = "pausa"
            enviar("pausa")
        elseif E.estado == "pausa" or E.estado == "error" then
            E.estado = "conectando"
            enviar("sigue")
        else
            return Musica.reproducirEmisora(emisora)
        end
        avisar("estado")
        return
    end
    if not actual then
        -- nada cargado: la última que sonó, o la primera de la lista
        if Musica.ultima() then return Musica.continuar() end
        if #Musica.canciones() > 0 then return Musica.reproducir(1, 0) end
        return
    end
    if E.estado == "reproduciendo" then
        E.estado = "pausa"
        enviar("pausa")
        Musica.recordarPosicion(true)
    elseif E.estado == "pausa" then
        E.estado = "reproduciendo"
        enviar("sigue")
    else
        return Musica.reproducir(actual, 0)
    end
    avisar("estado")
end

function Musica.pausar()
    if E.estado == "reproduciendo" then Musica.alternar() end
end

--- Siguiente según el orden; «manual» ignora «repetir una».
function Musica.siguiente(manual)
    if emisora then return Musica.reproducirEmisora(emisora % #Musica.EMISORAS + 1) end
    local l = Musica.canciones()
    if #l == 0 then return end
    if not orden then hacerOrden(actual or 1) end
    local a = ajustes()
    if not manual and a.repetir == "una" and actual then
        return Musica.reproducir(actual, 0)
    end
    local p = paso + 1
    if p > #orden then
        if not manual and a.repetir == "no" then
            E.estado = "detenido"
            enviar("detener")
            avisar("estado")
            return
        end
        p = 1
    end
    Musica.reproducir(orden[p], 0)
end

--- Anterior; con más de 3 s de canción, vuelve a su principio.
function Musica.anterior()
    if emisora then return Musica.reproducirEmisora((emisora - 2) % #Musica.EMISORAS + 1) end
    if not actual then return end
    if (E.pos or 0) > 3 then return Musica.ir(0) end
    if not orden then hacerOrden(actual) end
    local p = paso - 1
    if p < 1 then p = #orden end
    Musica.reproducir(orden[p], 0)
end

function Musica.ir(seg)
    if emisora or not Musica.activa() then return end
    E.pos = math.max(0, seg)
    enviar(string.format("ir %d", E.pos))
    avisar("pos")
end

function Musica.mover(delta)
    if not Musica.activa() then return end
    local destino = (E.pos or 0) + delta
    if E.dur and E.dur > 0 then destino = math.min(destino, E.dur - 1) end
    Musica.ir(destino)
end

function Musica.volumen(v)
    local a = ajustes()
    if v == nil then return a.vol end
    a.vol = math.max(0, math.min(150, math.floor(v + 0.5)))
    guardarAjustes()
    if Musica.activa() then enviar("vol " .. a.vol) end
    avisar("volumen")
    return a.vol
end

function Musica.repetir(modo)
    local a = ajustes()
    if modo then
        a.repetir = modo
        guardarAjustes()
        avisar("ajustes")
    end
    return a.repetir
end

function Musica.aleatorio(si)
    local a = ajustes()
    if si ~= nil then
        a.aleatorio = si and true or nil
        guardarAjustes()
        if actual then hacerOrden(actual) else orden = nil end
        avisar("ajustes")
    end
    return a.aleatorio and true or false
end

--- Reproduce toda la lista desde el principio (o en orden aleatorio).
function Musica.todo(aleatorio)
    Musica.aleatorio(aleatorio and true or false)
    local l = Musica.canciones()
    if #l == 0 then return end
    hacerOrden(aleatorio and math.random(#l) or 1)
    Musica.reproducir(orden[1], 0)
end

function Musica.recordarPosicion(guardar)
    local c = Musica.actual()
    if not c then return end
    local a = ajustes()
    a.ultimo = { ruta = c.ruta, pos = math.floor(E.pos or 0) }
    if guardar then guardarAjustes() end
end

function Musica.detener()
    Musica.recordarPosicion(true)
    Musica.apagarEn(nil)
    if actual or emisora then enviar("detener") end
    actual = nil
    emisora = nil
    E = { estado = "detenido", pos = 0, dur = 0 }
    avisar("estado")
end

--- Al salir de la app: cierra el motor (si estaba corriendo).
function Musica.cerrar()
    Musica.recordarPosicion(true)
    Musica.guardarDuraciones()
    UIManager:unschedule(latido)
    if apagado then UIManager:unschedule(apagado.tarea) end
    apagado = nil
    pendientes = {}
    escribirFifo("salir")
    actual = nil
    emisora = nil
    E = { estado = "detenido", pos = 0, dur = 0 }
end

--- Temporizador: minutos (nil lo quita). Al cumplirse, pausa.
function Musica.apagarEn(minutos)
    if apagado then UIManager:unschedule(apagado.tarea) end
    apagado = nil
    if minutos and minutos > 0 then
        local tarea = function()
            apagado = nil
            Musica.pausar()
            avisar("ajustes")
        end
        apagado = { hora = os.time() + minutos * 60, tarea = tarea }
        UIManager:scheduleIn(minutos * 60, tarea)
    end
    avisar("ajustes")
end

--- Minutos que faltan para apagar, o nil.
function Musica.faltaApagar()
    if not apagado then return nil end
    return math.max(1, math.ceil((apagado.hora - os.time()) / 60))
end

--- El Kindle se va a dormir: pausa (al despertar sigue en pausa).
function Musica.alSuspender()
    if Musica.sonando() then Musica.alternar() end
end

--- Texto de la insignia de la barra: «♪ ▶», «♪ ‖» o nil.
function Musica.insignia()
    if not actual and not emisora then return nil end
    if E.estado == "reproduciendo" or (emisora and E.estado == "conectando") then return "\u{F001} \u{F04B}" end
    if E.estado == "pausa" then return "\u{F001} \u{F04C}" end
    return nil
end

--- Texto de la fila del panel lateral.
--- Texto de la fila «Radio por internet» del panel lateral: la emisora puesta, si la hay.
function Musica.textoRadio()
    local em = Musica.emisora()
    if em and Musica.activa() then
        return "Radio · " .. (E.estado == "pausa" and "‖ " or "▶ ") .. em.nombre
    end
    return "Radio por internet"
end

function Musica.textoPanel()
    local c = Musica.actual()
    if c and Musica.activa() then
        return "Música · " .. (E.estado == "reproduciendo" and "▶ " or "‖ ") .. c.titulo
    end
    local n = #Musica.canciones(true)
    if n == 0 then return "Música · sin canciones" end
    return "Música · " .. n .. (n == 1 and " canción" or " canciones")
end

---------------------------------------------------------------- latido

local ultimo_latido = nil

local ultimo_rescate = 0

latido = function()
    -- diagnóstico: si el latido (cada 1 s) llega muy tarde, BSH está sin CPU
    local ok_t, t = pcall(function() local time = require("ui/time") return time.to_ms(time.now()) end)
    if ok_t and t then
        if ultimo_latido and t - ultimo_latido > 3000 then
            local tarde = t - ultimo_latido
            logger.warn(string.format("[BSH-K3] música: BSH atrasado %d ms (estado %s)", tarde, E.estado))
            -- muy atrasado: el registro dice cómo está el JIT (como mucho una vez cada 2 minutos)
            if tarde > 10000 and t - ultimo_rescate > 120000 then
                ultimo_rescate = t
                local ok_j, J = pcall(require, "bsh_k3_jit")
                if ok_j then
                    logger.warn("[BSH-K3]", J.resumen())
                    logger.warn("[BSH-K3] memoria baja:", (J.mapa()))
                end
            end
        end
        ultimo_latido = t
    end
    local e = leerEstado()
    if e and emisora then
        -- la radio: conectando / reproduciendo / pausa, o un error cuando dejó de reintentar
        local em = Musica.EMISORAS[emisora]
        if e.marca == tostring(marca) and e.archivo == em.url then
            local antes = E.estado
            if e.estado == "error" then
                if antes ~= "error" then
                    logger.warn("[BSH-K3] radio:", e.error)
                    E.estado, E.error = "error", e.error
                    avisar("estado")
                end
            elseif e.estado == "reproduciendo" or e.estado == "conectando" or e.estado == "pausa" then
                E.estado, E.pos, E.error = e.estado, e.pos, nil
                if E.estado ~= antes then avisar("estado") else avisar("pos") end
            end
        end
    elseif e and actual then
        local antes = E.estado
        local cancion = Musica.canciones()[actual]
        -- el estado es de la última canción pedida (no de la anterior, mientras el motor cambia)
        if cancion and e.marca == tostring(marca) and e.archivo == cancion.ruta then
            if e.estado == "fin" then
                if fin_atendido ~= marca then
                    fin_atendido = marca
                    errores_seguidos = 0
                    E.pos = E.dur
                    Musica.siguiente(false)
                    Musica.anunciar()
                end
            elseif e.estado == "error" then
                if fin_atendido ~= marca then
                    fin_atendido = marca
                    errores_seguidos = errores_seguidos + 1
                    logger.warn("[BSH-K3] música, error:", e.error)
                    if errores_seguidos < 3 and #Musica.canciones() > 1 then
                        Musica.siguiente(true)
                    else
                        E.estado, E.error = "error", e.error
                        avisar("estado")
                    end
                end
            else
                errores_seguidos = 0
                E.estado, E.pos, E.dur, E.error = e.estado, e.pos, e.dur, nil
                E.kbps = tonumber(e.kbps)
                if E.estado ~= antes then avisar("estado") else avisar("pos") end
            end
        end
    end
    if Musica.activa() then
        local ahora = os.time()
        if E.estado == "reproduciendo" then
            -- mientras suena, que el Kindle no se duerma solo
            if ahora - ultimo_t1 >= 240 then
                ultimo_t1 = ahora
                local powerd = Device:getPowerDevice()
                if Device:isKindle() and powerd.resetT1Timeout then pcall(powerd.resetT1Timeout, powerd) end
            end
            if ahora - ultimo_guardado >= 30 then
                ultimo_guardado = ahora
                Musica.recordarPosicion(true)
            end
        end
        UIManager:scheduleIn(1, latido)
    else
        ultimo_latido = nil
    end
end

--- Al cambiar de canción sola: un aviso breve con el título, si no se está viendo el reproductor.
function Musica.anunciar()
    local top = UIManager:getNthTopWidget()
    if top and top.name == "bsh_k3_reproductor" then return end
    local c = Musica.actual()
    if not c or not Musica.sonando() then return end
    local InfoMessage = require("ui/widget/infomessage")
    UIManager:show(InfoMessage:new{ text = "\u{F001}  Ahora suena: " .. c.titulo, timeout = 3 })
end

--- Para bsh_dispositivo: con música sonando, el reposo propio no cuenta.
function Musica.ocupado()
    return Musica.sonando()
end

return Musica
