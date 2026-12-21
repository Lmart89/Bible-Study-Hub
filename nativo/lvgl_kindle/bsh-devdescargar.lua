--[[--
Descarga el devocional de una fuente para BSH-LVGL (el módulo nativo solo lee días guardados).

    luajit bsh-devdescargar.lua <carpeta> [clave] [forzar]

Usa el mismo código y formato que BSH táctil (bsh_devocional.lua / bsh_odb.lua): deja el día en
/mnt/us/bsh-touch/settings/devocionales/<carpeta>/<clave>.lua, que es lo que lee el módulo
nativo. Necesita el LuaJIT y los módulos de KOReader (/mnt/us/koreader) y BSH táctil
(/mnt/us/bsh-touch/app). La red la prepara quien llama.

Salida: una sola línea
    OK<TAB>clave<TAB>título<TAB>fuente
    ERR<TAB>mensaje
--]]--

local DIR = "/mnt/us/bsh-touch/settings/devocionales"
local APP = "/mnt/us/bsh-touch/app"
local KO = "/mnt/us/koreader"
local SAL = "/tmp/bshdev_curl.out"

package.path = KO .. "/common/?.lua;" .. KO .. "/frontend/?.lua;" .. APP .. "/?.lua;" .. package.path

local carpeta = arg[1] or ""
local clave = arg[2]
if clave == "-" or clave == "" then clave = nil end
local forzar = arg[3] == "1"

local function limpio(s)
    return (tostring(s or ""):gsub("[\t\r\n]+", " "))
end

local function terminar(ok, ...)
    print((ok and "OK\t" or "ERR\t") .. table.concat({ ... }, "\t"))
    os.exit(ok and 0 or 1)
end

local function fallo(mensaje)
    terminar(false, limpio(mensaje))
end

local function leer(ruta)
    local f = io.open(ruta, "rb")
    if not f then return nil end
    local s = f:read("*a")
    f:close()
    return s
end

local function escribir(ruta, datos)
    local tmp = ruta .. ".tmp"
    local f = io.open(tmp, "wb")
    if not f then return false end
    f:write(datos)
    f:close()
    os.remove(ruta)
    return os.rename(tmp, ruta) and true or false
end

-- GET con curl (en el Kindle no hay cliente HTTP en Lua sin cargar KOReader entero).
-- Devuelve el texto, o nil y un mensaje.
local function bajar(url)
    if type(url) ~= "string" or not url:match("^https?://") then return nil, "dirección no válida" end
    local q = url:gsub("'", "%%27")
    local f = io.popen("/usr/bin/curl -sS -L --max-time 45 -A 'Bible-Study-Hub' -o '" .. SAL ..
        "' -w '%{http_code}' '" .. q .. "' 2>/dev/null")
    if not f then return nil, "no se pudo lanzar curl" end
    local codigo = f:read("*a")
    f:close()
    local n = tonumber(codigo)
    if not n or n == 0 then return nil, "sin conexión a Internet" end
    if n ~= 200 then return nil, "la web respondió con el error " .. n end
    local s = leer(SAL)
    os.remove(SAL)
    if not s or s == "" then return nil, "la respuesta llegó vacía" end
    return s
end

-- El identificador de carpeta que usa BSH táctil (Devocionales.carpeta).
local function idDe(url)
    return (url:gsub("^%a+://", ""):gsub("[^%w]+", "_"):gsub("^_+", ""):gsub("_+$", ""):sub(1, 80))
end

local function fuenteDe(carpeta)
    local ok, ajustes = pcall(dofile, "/mnt/us/bsh-touch/settings.reader.lua")
    if ok and type(ajustes) == "table" and type(ajustes.bsh_devocional_fuentes) == "table" then
        for _, f in ipairs(ajustes.bsh_devocional_fuentes) do
            if type(f) == "table" and type(f.url) == "string" and idDe(f.url) == carpeta then
                return f
            end
        end
    end
    -- sin ajustes legibles: la dirección propia del feed (atom:link rel="self")
    local xml = leer(DIR .. "/" .. carpeta .. "/feed.xml")
    if xml then
        local href = xml:match('<atom:link[^>]-href="([^"]+)"[^>]-rel="self"')
            or xml:match('<atom:link[^>]-rel="self"[^>]-href="([^"]+)"')
        if href then return { url = href } end
    end
    return nil
end

local function principal()
    if carpeta == "" then fallo("falta la carpeta de la fuente") end
    local fuente = fuenteDe(carpeta)
    if not fuente then fallo("no encontré la fuente " .. carpeta) end

    local Dev = require("bsh_devocional")
    local ODB = require("bsh_odb")
    local dkjson = require("dkjson")
    local dump = require("dump")

    local xml, err = bajar(fuente.url)
    if not xml then fallo(err) end
    local feed, e2 = Dev.leerFeed(xml)
    if not feed then fallo(e2 or "el feed no se pudo leer") end

    local entrada
    if clave then
        for _, e in ipairs(feed.entradas) do
            if e.clave == clave then entrada = e break end
        end
    else
        clave = os.date("%Y-%m-%d")
        for _, e in ipairs(feed.entradas) do
            if e.clave == clave then entrada = e break end
        end
        if not entrada then
            entrada = feed.entradas[1]
            clave = entrada and entrada.clave
        end
    end
    if not entrada then fallo("el feed no trae el día " .. tostring(clave)) end

    local rutaDia = DIR .. "/" .. carpeta .. "/" .. clave .. ".lua"
    if not forzar and leer(rutaDia) then
        terminar(true, clave, entrada.titulo or "", fuente.nombre or "")
    end

    local dia
    if entrada.completo and entrada.contenido then
        dia = Dev.dia(entrada, nil)
    else
        local pagina
        local api = ODB.url(entrada)
        if api then
            local js = bajar(api)
            if js then
                local p = ODB.leer(js, function(t) return dkjson.decode(t) end)
                if p then pagina = p end
            end
        end
        if not pagina and entrada.enlace and entrada.enlace ~= "" then
            local html = bajar(entrada.enlace)
            if html then pagina = Dev.leerPagina(html) end
        end
        if not pagina then fallo("no se encontró el texto del devocional de " .. clave) end
        dia = Dev.dia(entrada, pagina)
    end
    if type(dia) ~= "table" or not dia.clave then fallo("no se pudo armar el devocional") end
    dia.fuente = fuente.nombre or dia.fuente or feed.titulo

    os.execute("mkdir -p '" .. DIR .. "/" .. carpeta .. "'")
    escribir(DIR .. "/" .. carpeta .. "/feed.xml", xml)
    if not escribir(rutaDia, "return " .. dump(dia) .. "\n") then
        fallo("no se pudo guardar el devocional")
    end

    -- podar: se guardan los «max_dias» más recientes (como BSH táctil)
    local maxd = tonumber(fuente.max_dias) or 40
    local dias = {}
    local p = io.popen("ls '" .. DIR .. "/" .. carpeta .. "' 2>/dev/null")
    if p then
        for n in p:lines() do
            if n:match("^%d%d%d%d%-%d%d%-%d%d%.lua$") then dias[#dias + 1] = n end
        end
        p:close()
    end
    table.sort(dias)
    for i = 1, #dias - maxd do
        os.remove(DIR .. "/" .. carpeta .. "/" .. dias[i])
    end

    terminar(true, dia.clave, dia.titulo or entrada.titulo or "", dia.fuente or "")
end

local ok, err = pcall(principal)
if not ok then fallo(err) end
