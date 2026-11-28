--[[--
«Devocional de hoy» (PW3): las fuentes de devocionales, añadir y quitar fuentes, descargar el
devocional del día y leerlo con los estilos de la app.

  * Lista de fuentes (pantalla completa): cada fuente es un feed RSS. Viene con «Leyendo la Biblia»
    de Coalición por el Evangelio. Tocar una fuente abre el devocional de hoy; si no está guardado,
    lo descarga (pide encender el Wi-Fi si hace falta).
  * Vista del día: el devocional limpio (bsh_devocional), con los ajustes de lectura de «Comentarios
    y diccionarios». Arriba, la fecha ▾ para elegir otro día del feed; deslizar a los lados cambia de
    día. Las citas bíblicas abren una vista previa con la Biblia del usuario; las lecturas del día
    abren el capítulo en el lector.
  * Lo descargado se guarda en settings/devocionales/<fuente>/ (el feed y cada día ya limpio), así
    se lee sin conexión. Se conservan los últimos MAX_DIAS días de cada fuente.

    Devocionales.Pantalla:new{ biblia = db, plugin_path = …, al_abrir = function(libro, cap, verso) …,
                               al_cambiar_ajustes = function(seccion) … }
--]]--

local Blitbuffer = require("ffi/blitbuffer")
local ButtonDialog = require("ui/widget/buttondialog")
local ConfirmBox = require("ui/widget/confirmbox")
local DataStorage = require("datastorage")
local Device = require("device")
local Font = require("ui/font")
local FrameContainer = require("ui/widget/container/framecontainer")
local Geom = require("ui/geometry")
local GestureRange = require("ui/gesturerange")
local HorizontalSpan = require("ui/widget/horizontalspan")
local InfoMessage = require("ui/widget/infomessage")
local InputContainer = require("ui/widget/container/inputcontainer")
local LineWidget = require("ui/widget/linewidget")
local ScrollHtmlWidget = require("ui/widget/scrollhtmlwidget")
local Size = require("ui/size")
local TextBoxWidget = require("ui/widget/textboxwidget")
local TextWidget = require("ui/widget/textwidget")
local UIManager = require("ui/uimanager")
local VerticalGroup = require("ui/widget/verticalgroup")
local VerticalSpan = require("ui/widget/verticalspan")
local lfs = require("libs/libkoreader-lfs")
local logger = require("logger")
local Ajustes = require("bsh_ajustes_lectura")
local Dev = require("bsh_devocional")
local Http = require("bsh_http")
local ODB = require("bsh_odb")
local UI = require("bsh_ui")
local Input = Device.input
local Screen = Device.screen

local Devocionales = {}

Devocionales.PREDETERMINADA = {
    nombre = "Leyendo la Biblia",
    autor = "Coalición por el Evangelio",
    url = "https://www.coalicionporelevangelio.org/leyendo-la-biblia/feed/",
}
-- Fuentes que se pueden añadir con un toque (Fuentes sugeridas…)
Devocionales.SUGERIDAS = {
    Devocionales.PREDETERMINADA,
    { nombre = "Nuestro Pan Diario", autor = "Ministerios Nuestro Pan Diario", url = "https://nuestropandiario.org/feed/" },
    { nombre = "A Bible Devotion", autor = "adevotion.org (inglés)", url = "https://adevotion.org/feed/" },
}
Devocionales.MAX_DIAS = 40
local AJUSTE_FUENTES = "bsh_devocional_fuentes"
local AJUSTE_LECTURAS = "bsh_devocional_lecturas" -- mostrar también el texto bíblico de la página

local ICONOS = { fuente = "\u{F09E}", mas = "\u{F067}", quitar = "\u{F014}", hoy = "\u{F073}", editar = "\u{F040}",
    autor = "\u{F007}", enlace = "\u{F0C1}", dias = "\u{F187}", subir = "\u{F062}", bajar = "\u{F063}",
    comprobar = "\u{F021}", borrar = "\u{F1F8}", sugeridas = "\u{F005}" }
Devocionales.OPCIONES_DIAS = { 10, 20, 40, 60, 100 }

--- Fuentes y archivos ------------------------------------------------------------------

function Devocionales.fuentes()
    local f = G_reader_settings:readSetting(AJUSTE_FUENTES)
    if type(f) ~= "table" then
        f = { { nombre = Devocionales.PREDETERMINADA.nombre, autor = Devocionales.PREDETERMINADA.autor,
            url = Devocionales.PREDETERMINADA.url } }
    end
    return f
end

--- Las sugeridas que no están en la lista (se compara la dirección sin http/https ni www).
function Devocionales.sugeridasQueFaltan()
    local function clave(u) return (u or ""):gsub("^%a+://", ""):gsub("^www%.", ""):gsub("/+$", "") end
    local hay = {}
    for _, f in ipairs(Devocionales.fuentes()) do hay[clave(f.url)] = true end
    local faltan = {}
    for _, s in ipairs(Devocionales.SUGERIDAS) do
        if not hay[clave(s.url)] then faltan[#faltan + 1] = s end
    end
    return faltan
end

function Devocionales.guardarFuentes(lista)
    G_reader_settings:saveSetting(AJUSTE_FUENTES, lista)
    if G_reader_settings.flush then G_reader_settings:flush() end
end

--- Carpeta de una fuente: settings/devocionales/<dirección sin símbolos>.
function Devocionales.carpeta(fuente)
    local id = fuente.url:gsub("^%a+://", ""):gsub("[^%w]+", "_"):gsub("^_+", ""):gsub("_+$", ""):sub(1, 80)
    return DataStorage:getSettingsDir() .. "/devocionales/" .. id
end

--- Crea la carpeta y las que le falten por encima.
local function crearCarpetas(ruta)
    local actual = ruta:sub(1, 1) == "/" and "" or "."
    for parte in ruta:gmatch("[^/]+") do
        actual = actual .. "/" .. parte
        if lfs.attributes(actual, "mode") ~= "directory" then lfs.mkdir(actual) end
    end
    return lfs.attributes(ruta, "mode") == "directory"
end

local function leer(ruta)
    local f = io.open(ruta, "rb")
    if not f then return nil end
    local t = f:read("*a")
    f:close()
    return t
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

--- Lector de JSON (dkjson, que viene con KOReader en common/): function(texto) → tabla, o nil.
function Devocionales.json()
    for _, m in ipairs({ "dkjson", "json" }) do
        local ok, lib = pcall(require, m)
        if ok and type(lib) == "table" and lib.decode then
            return function(texto)
                local datos = lib.decode(texto)
                if type(datos) ~= "table" then error("no es JSON") end
                return datos
            end
        end
    end
end

--- Hoy, como en las claves de los días: «2026-11-17».
function Devocionales.hoy()
    return os.date("%Y-%m-%d")
end

--- El feed guardado de una fuente (ya leído), o nil.
function Devocionales.feedGuardado(fuente)
    local xml = leer(Devocionales.carpeta(fuente) .. "/feed.xml")
    return xml and Dev.leerFeed(xml) or nil
end

--- Un día guardado (tabla de Dev.dia), o nil.
function Devocionales.diaGuardado(fuente, clave)
    if not clave then return nil end
    local f = loadfile(Devocionales.carpeta(fuente) .. "/" .. clave .. ".lua")
    if not f then return nil end
    local ok, dia = pcall(f)
    return ok and type(dia) == "table" and dia or nil
end

local function guardarDia(fuente, dia)
    local dump = require("dump")
    local carpeta = Devocionales.carpeta(fuente)
    if not crearCarpetas(carpeta) then return false end
    return escribir(carpeta .. "/" .. dia.clave .. ".lua", "return " .. dump(dia) .. "\n")
end

--- Los días guardados de una fuente («2026-11-17.lua»…), del más reciente al más viejo.
function Devocionales.diasGuardados(fuente)
    local carpeta = Devocionales.carpeta(fuente)
    local dias = {}
    if lfs.attributes(carpeta, "mode") ~= "directory" then return dias end
    for n in lfs.dir(carpeta) do
        if n:match("^%d%d%d%d%-%d%d%-%d%d%.lua$") then dias[#dias + 1] = n end
    end
    table.sort(dias, function(a, b) return a > b end)
    return dias
end

--- Cuántos días se conservan de una fuente (su ajuste o MAX_DIAS).
function Devocionales.maxDias(fuente)
    return tonumber(fuente.max_dias) or Devocionales.MAX_DIAS
end

--- Borra los días más viejos: se quedan los maxDias más recientes.
local function podar(fuente)
    local carpeta = Devocionales.carpeta(fuente)
    local dias = Devocionales.diasGuardados(fuente)
    for i = Devocionales.maxDias(fuente) + 1, #dias do os.remove(carpeta .. "/" .. dias[i]) end
end
Devocionales.podar = podar

--- Borra lo guardado de una fuente (los días y, si todo = true, también el feed y la carpeta).
function Devocionales.borrarGuardado(fuente, todo)
    local carpeta = Devocionales.carpeta(fuente)
    if lfs.attributes(carpeta, "mode") ~= "directory" then return end
    for n in lfs.dir(carpeta) do
        if n ~= "." and n ~= ".." and (todo or n:match("^%d%d%d%d%-%d%d%-%d%d%.lua$")) then
            os.remove(carpeta .. "/" .. n)
        end
    end
    if todo then lfs.rmdir(carpeta) end
end

--- Descargas (con la red ya encendida) ----------------------------------------------------

--- Descarga y guarda el feed. Devuelve el feed leído, o nil y el error.
function Devocionales.descargarFeed(fuente)
    local xml, err = Http.obtener(fuente.url)
    if not xml then return nil, err end
    local feed, err2 = Dev.leerFeed(xml)
    if not feed then return nil, err2 end
    if crearCarpetas(Devocionales.carpeta(fuente)) then
        escribir(Devocionales.carpeta(fuente) .. "/feed.xml", xml)
    end
    return feed
end

--- Descarga la página de una entrada, la limpia y la guarda. Si la página no sirve pero el feed
-- trajo el texto, se usa ese. Devuelve el día, o nil y el error.
function Devocionales.descargarDia(fuente, entrada)
    local pagina
    -- Atom con <content>: el feed ya trae el texto completo, no hace falta la página
    if entrada.completo and entrada.contenido then
        local dia = Dev.dia(entrada, nil)
        dia.fuente = fuente.nombre
        if dia.clave then
            guardarDia(fuente, dia)
            podar(fuente)
        end
        return dia
    end
    -- Nuestro Pan Diario / Our Daily Bread: la página se arma con JavaScript; el día viene de su API
    local api = ODB.url(entrada)
    if api then
        local texto, err = Http.obtener(api)
        if texto then
            local decodificar = Devocionales.json()
            if decodificar then pagina, err = ODB.leer(texto, decodificar) else err = "falta el lector de JSON" end
        end
        if not pagina then
            if not entrada.contenido then return nil, err end
        else
            local dia = Dev.dia(entrada, pagina)
            dia.fuente = fuente.nombre
            if dia.clave then
                guardarDia(fuente, dia)
                podar(fuente)
            end
            return dia
        end
    end
    if not pagina and entrada.enlace and entrada.enlace ~= "" then
        local html, err = Http.obtener(entrada.enlace)
        if html then
            pagina = Dev.leerPagina(html)
        elseif not entrada.contenido then
            return nil, err
        end
    end
    if not pagina and not entrada.contenido then return nil, "no se encontró el texto del devocional" end
    local dia = Dev.dia(entrada, pagina)
    dia.fuente = fuente.nombre
    if dia.clave then
        guardarDia(fuente, dia)
        podar(fuente)
    end
    return dia
end

--- La entrada del feed para una clave («2026-11-17»); sin clave, la de hoy o la más reciente.
function Devocionales.entrada(feed, clave)
    clave = clave or Devocionales.hoy()
    for i, e in ipairs(feed.entradas) do
        if e.clave == clave then return e, i end
    end
    return feed.entradas[1], 1
end

--- Pide la red (si está apagada pregunta antes de encender el Wi-Fi) y luego llama a accion().
function Devocionales.conRed(accion, al_cancelar)
    local ok, N = pcall(require, "ui/network/manager")
    if not ok or not N or N:isConnected() then return accion() end
    UIManager:show(ConfirmBox:new{
        text = "El Wi-Fi está apagado o sin red.\n¿Encenderlo para descargar el devocional?",
        ok_text = "Encender",
        cancel_text = "Cancelar",
        ok_callback = function() N:turnOnWifiAndWaitForConnection(accion) end,
        cancel_callback = al_cancelar,
    })
end

--- Muestra «texto…» mientras trabajo() descarga (en el siguiente instante, para que se vea el aviso).
function Devocionales.conAviso(texto, trabajo)
    local aviso = InfoMessage:new{ text = texto, dismissable = false }
    UIManager:show(aviso)
    UIManager:forceRePaint()
    UIManager:nextTick(function()
        local ok, err = pcall(trabajo)
        UIManager:close(aviso)
        if not ok then
            logger.warn("[BSH] devocional:", err)
            UIManager:show(InfoMessage:new{ text = "Algo falló al descargar:\n" .. tostring(err) })
        end
    end)
end

--- Pantalla de un día --------------------------------------------------------------------

local Vista = InputContainer:extend{
    name = "bsh_devocional_vista",
    covers_fullscreen = true,
    fuente = nil, feed = nil, dia = nil, biblia = nil, plugin_path = nil,
    al_abrir = nil, al_cambiar_ajustes = nil, lista = nil,
}

function Vista:init()
    self.dimen = Geom:new{ x = 0, y = 0, w = Screen:getWidth(), h = Screen:getHeight() }
    self.ajustes = Ajustes.leer("modulos")
    if Device:hasKeys() then self.key_events.Close = { { Input.group.Back } } end
    if Device:isTouchDevice() then
        self.ges_events.Deslizar = { GestureRange:new{ ges = "swipe", range = function() return self.dimen end } }
    end
    self:buildLayout()
end

--- «mar 17 nov» para la barra.
local MESES_CORTOS = { "ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic" }
local function fechaCorta(f)
    if not f then return "Devocional" end
    return (f.semana and (f.semana:sub(1, 3) .. " ") or "") .. f.dia .. " " .. MESES_CORTOS[f.mes]
end

function Vista:buildLayout()
    local screen_w, screen_h = Screen:getWidth(), Screen:getHeight()
    local lateral, superior, inferior = Ajustes.medidas(self.ajustes)
    local barra = UI.barra{
        texto = fechaCorta(self.dia and self.dia.fecha) .. (self.feed and " ▾" or ""),
        al_tocar = function() self:elegirDia() end,
        izquierda = { { icono = "chevron.left", callback = function() self:onClose() end } },
        derecha = { { archivo = self.plugin_path .. "/iconos/puntos.svg", callback = function() self:menuPuntos() end } },
        show_parent = self,
    }
    self.html = Dev.html(self.dia, { lecturas = G_reader_settings:isTrue(AJUSTE_LECTURAS) })
    local alto = screen_h - barra:getSize().h - superior - inferior
    self.html_widget = ScrollHtmlWidget:new{
        html_body = self.html,
        css = Dev.CSS .. Ajustes.css(self.ajustes),
        default_font_size = Ajustes.letra(self.ajustes),
        width = screen_w - 2 * lateral,
        height = alto,
        dialog = self,
        html_link_tapped_callback = function(link) self:onEnlace(link) end,
    }
    self[1] = FrameContainer:new{
        width = screen_w, height = screen_h,
        background = Blitbuffer.COLOR_WHITE, bordersize = 0, padding = 0, margin = 0,
        VerticalGroup:new{
            align = "center",
            HorizontalSpan:new{ width = screen_w },
            barra,
            VerticalSpan:new{ width = superior },
            self.html_widget,
        },
    }
end

function Vista:refresh()
    self:free()
    self:buildLayout()
    UIManager:setDirty(self, "ui")
end

--- Cierra esta vista y la lista, y abre el pasaje en el lector.
function Vista:irAlLector(libro, cap, verso)
    UIManager:close(self)
    if self.lista then UIManager:close(self.lista) end
    if self.al_abrir then self.al_abrir(libro, cap, verso) end
end

function Vista:onEnlace(link)
    local uri = link and link.uri or ""
    local libro, cap = uri:match("^verso://capitulo%-(%d+)%-(%d+)$")
    if libro then return self:irAlLector(tonumber(libro), tonumber(cap)) end
    UI.previaVerso{
        uri = uri,
        biblia = self.biblia,
        al_abrir = self.al_abrir and function(l, c, v) self:irAlLector(l, c, v) end,
    }
end

--- Otro día del feed (paso = +1: anterior; -1: siguiente). El feed va del más reciente al más viejo.
function Vista:moverDia(paso)
    if not self.feed then return end
    local _, i = Devocionales.entrada(self.feed, self.dia and self.dia.clave)
    local otra = self.feed.entradas[i + paso]
    if not otra then
        UIManager:show(InfoMessage:new{ text = paso > 0 and "No hay días anteriores en el feed." or "Este es el día más reciente.", timeout = 2 })
        return
    end
    self:mostrarEntrada(otra)
end

--- Muestra una entrada: la guardada o, si no está, la descarga.
function Vista:mostrarEntrada(entrada, forzar)
    local guardado = not forzar and Devocionales.diaGuardado(self.fuente, entrada.clave)
    if guardado then
        self.dia = guardado
        return self:refresh()
    end
    Devocionales.conRed(function()
        Devocionales.conAviso("Descargando el devocional…", function()
            local dia, err = Devocionales.descargarDia(self.fuente, entrada)
            if not dia then
                return UIManager:show(InfoMessage:new{ text = "No se pudo descargar:\n" .. tostring(err) })
            end
            self.dia = dia
            self:refresh()
        end)
    end)
end

function Vista:onDeslizar(_arg, ges)
    if ges.direction == "west" then self:moverDia(-1) return true end
    if ges.direction == "east" then self:moverDia(1) return true end
end

--- Fecha ▾: los días del feed, con ✓ los ya guardados.
function Vista:elegirDia()
    if not self.feed then return end
    local dialogo
    local filas = {}
    for _, e in ipairs(self.feed.entradas) do
        if #filas >= 30 then break end
        local guardado = Devocionales.diaGuardado(self.fuente, e.clave) ~= nil
        local actual = self.dia and e.clave == self.dia.clave
        filas[#filas + 1] = { {
            text = (actual and "▸ " or "") .. fechaCorta(e.fecha) .. (guardado and " ✓" or "") .. " · " .. e.titulo,
            align = "left",
            callback = function()
                UIManager:close(dialogo)
                if not actual then self:mostrarEntrada(e) end
            end,
        } }
    end
    dialogo = ButtonDialog:new{ title = self.fuente.nombre .. "\n✓ = guardado para leer sin conexión",
        title_align = "center", buttons = filas }
    UIManager:show(dialogo)
end

--- ⋮: actualizar, texto de las lecturas, ajustes de lectura.
function Vista:menuPuntos()
    local dialogo
    local function opcion(texto, accion)
        return { { text = texto, callback = function()
            UIManager:close(dialogo)
            accion()
        end } }
    end
    local con_lecturas = G_reader_settings:isTrue(AJUSTE_LECTURAS)
    dialogo = ButtonDialog:new{
        buttons = {
            opcion("Día anterior", function() self:moverDia(1) end),
            opcion("Día siguiente", function() self:moverDia(-1) end),
            opcion("Volver a descargar este día", function()
                local entrada = self.feed and Devocionales.entrada(self.feed, self.dia and self.dia.clave)
                if entrada then self:mostrarEntrada(entrada, true) end
            end),
            opcion(con_lecturas and "Ocultar el texto de las lecturas" or "Mostrar el texto de las lecturas", function()
                G_reader_settings:saveSetting(AJUSTE_LECTURAS, not con_lecturas)
                self:refresh()
            end),
            opcion("Ajustes de lectura…", function()
                Ajustes.dialogo{ seccion = "modulos", en = "modulos", al_cambiar = function(seccion)
                    if seccion == "modulos" then
                        self.ajustes = Ajustes.leer("modulos")
                        self:refresh()
                    elseif self.al_cambiar_ajustes then
                        self.al_cambiar_ajustes(seccion)
                    end
                end }
            end),
        },
    }
    UIManager:show(dialogo)
end

function Vista:onShow()
    UIManager:setDirty(self, "flashui")
    return true
end

function Vista:onCloseWidget()
    UIManager:setDirty(nil, "flashui")
end

function Vista:onClose()
    UIManager:close(self)
    if self.lista then self.lista:rehacer() end
    return true
end

Devocionales.Vista = Vista
Devocionales.fechaCorta = fechaCorta

--- Lista de fuentes («Devocional de hoy») ---------------------------------------------------

local Pantalla = InputContainer:extend{
    name = "bsh_devocionales",
    covers_fullscreen = true,
    biblia = nil, plugin_path = nil, al_abrir = nil, al_cambiar_ajustes = nil,
    sin_cerrar = false, -- sin la ✕ de la barra (Kindle 3: se cierra con Back)
    ayuda = "Toca una fuente para leer su devocional de hoy. Lo descargado se puede leer sin conexión.",
    Editor = nil,       -- la clase del editor de fuentes (nil = Devocionales.Editor)
}

function Pantalla:init()
    self.dimen = Geom:new{ x = 0, y = 0, w = Screen:getWidth(), h = Screen:getHeight() }
    if Device:hasKeys() then self.key_events.Close = { { Input.group.Back } } end
    self:construir()
end

--- Texto a la derecha de cada fuente: «Hoy ✓», la fecha del último guardado o «›».
local function estado(fuente)
    if Devocionales.diaGuardado(fuente, Devocionales.hoy()) then return "Hoy ✓" end
    return "›"
end

function Pantalla:construir()
    local screen_w, screen_h = Screen:getWidth(), Screen:getHeight()
    local relleno = Size.padding.large
    local barra = UI.barra{
        texto = "Devocional de hoy",
        show_parent = self,
        derecha = not self.sin_cerrar and { { icono = "close", callback = function() self:onClose() end } } or nil,
    }
    local filas = VerticalGroup:new{ align = "left", barra }
    self.filas_menu = {}
    local function seccion(texto)
        filas[#filas + 1] = FrameContainer:new{ padding = relleno, bordersize = 0,
            TextWidget:new{ text = texto, face = Font:getFace("x_smallinfofont"), fgcolor = Blitbuffer.COLOR_DARK_GRAY } }
    end
    local function linea()
        filas[#filas + 1] = LineWidget:new{ dimen = Geom:new{ w = screen_w, h = Size.line.medium }, background = Blitbuffer.COLOR_GRAY }
    end
    local function fila(icono, texto, valor, callback)
        local f = UI.FilaMenu:new{ icono = ICONOS[icono], texto = texto, numero = valor, ancho = screen_w, callback = callback }
        filas[#filas + 1] = f
        self.filas_menu[#self.filas_menu + 1] = f
    end

    local fuentes = Devocionales.fuentes()
    seccion("Fuentes")
    if #fuentes == 0 then
        filas[#filas + 1] = FrameContainer:new{ padding = relleno, bordersize = 0,
            TextBoxWidget:new{ text = "No hay fuentes. Añade una con la dirección de su feed.",
                face = Font:getFace("cfont", 18), width = screen_w - 2 * relleno } }
    end
    for _, f in ipairs(fuentes) do
        fila("fuente", f.nombre, estado(f), function() self:abrirFuente(f) end)
    end
    linea()
    seccion("Administrar")
    fila("mas", "Añadir fuente…", nil, function() self:anadirFuente() end)
    if #fuentes > 0 then fila("editar", "Editar fuentes…", nil, function() self:editarFuentes() end) end
    if #Devocionales.sugeridasQueFaltan() > 0 then
        fila("sugeridas", "Fuentes sugeridas…", nil, function() self:elegirSugerida() end)
    end
    linea()
    -- en varias líneas si hace falta (la pantalla del Kindle 3 es estrecha)
    filas[#filas + 1] = FrameContainer:new{ padding = relleno, bordersize = 0,
        TextBoxWidget:new{ text = self.ayuda, face = Font:getFace("x_smallinfofont"),
            fgcolor = Blitbuffer.COLOR_DARK_GRAY, width = screen_w - 2 * relleno } }

    self[1] = FrameContainer:new{
        width = screen_w, height = screen_h,
        background = Blitbuffer.COLOR_WHITE, bordersize = 0, padding = 0, margin = 0,
        filas,
    }
end

function Pantalla:rehacer()
    self:free()
    self:construir()
    UIManager:setDirty(self, "ui")
end

--- Abre la vista de un día.
function Pantalla:mostrar(fuente, feed, dia)
    UIManager:show(Vista:new{
        fuente = fuente, feed = feed, dia = dia, biblia = self.biblia, plugin_path = self.plugin_path,
        al_abrir = self.al_abrir, al_cambiar_ajustes = self.al_cambiar_ajustes, lista = self,
    })
end

--- El devocional de hoy de una fuente: el guardado, o se descarga el feed y el día.
function Pantalla:abrirFuente(fuente)
    local hoy = Devocionales.hoy()
    local guardado = Devocionales.diaGuardado(fuente, hoy)
    if guardado then
        return self:mostrar(fuente, Devocionales.feedGuardado(fuente), guardado)
    end
    Devocionales.conRed(function()
        Devocionales.conAviso("Descargando «" .. fuente.nombre .. "»…", function()
            local feed, err = Devocionales.descargarFeed(fuente)
            if not feed then
                -- sin red o con error: lo último guardado, si hay
                local viejo = Devocionales.feedGuardado(fuente)
                local dia = viejo and Devocionales.diaGuardado(fuente, viejo.entradas[1].clave)
                if dia then
                    UIManager:show(InfoMessage:new{ text = "No se pudo actualizar (" .. tostring(err) .. ").\nSe muestra el último guardado.", timeout = 3 })
                    return self:mostrar(fuente, viejo, dia)
                end
                return UIManager:show(InfoMessage:new{ text = "No se pudo descargar «" .. fuente.nombre .. "»:\n" .. tostring(err) })
            end
            local entrada = Devocionales.entrada(feed, hoy)
            local dia = Devocionales.diaGuardado(fuente, entrada.clave)
            if not dia then
                local err2
                dia, err2 = Devocionales.descargarDia(fuente, entrada)
                if not dia then
                    return UIManager:show(InfoMessage:new{ text = "No se pudo descargar el devocional:\n" .. tostring(err2) })
                end
            end
            self:rehacer()
            self:mostrar(fuente, feed, dia)
        end)
    end)
end

--- Añadir una fuente: nombre (opcional) y dirección del feed; se comprueba descargándolo.
function Pantalla:anadirFuente()
    local MultiInputDialog = require("ui/widget/multiinputdialog")
    local dialogo
    dialogo = MultiInputDialog:new{
        title = "Añadir fuente de devocionales",
        fields = {
            { description = "Dirección del feed (RSS)", text = "", hint = "https://…/feed/" },
            { description = "Nombre (opcional)", text = "", hint = "Se toma del feed si lo dejas vacío" },
        },
        buttons = { {
            { text = "Cancelar", id = "close", callback = function() UIManager:close(dialogo) end },
            { text = "Añadir", is_enter_default = true, callback = function()
                local campos = dialogo:getFields()
                local url = (campos[1] or ""):gsub("^%s+", ""):gsub("%s+$", "")
                local nombre = (campos[2] or ""):gsub("^%s+", ""):gsub("%s+$", "")
                if not url:match("^https?://") then
                    return UIManager:show(InfoMessage:new{ text = "La dirección debe empezar con http:// o https://" })
                end
                UIManager:close(dialogo)
                self:comprobarFuente(url, nombre)
            end },
        } },
    }
    UIManager:show(dialogo)
    dialogo:onShowKeyboard()
end

function Pantalla:comprobarFuente(url, nombre)
    for _, f in ipairs(Devocionales.fuentes()) do
        if f.url == url then return UIManager:show(InfoMessage:new{ text = "Esa fuente ya está en la lista." }) end
    end
    Devocionales.conRed(function()
        Devocionales.conAviso("Comprobando el feed…", function()
            local fuente = { url = url, nombre = nombre ~= "" and nombre or nil }
            local feed, err = Devocionales.descargarFeed{ url = url }
            if not feed then
                return UIManager:show(InfoMessage:new{ text = "No se pudo añadir la fuente:\n" .. tostring(err) })
            end
            -- «Leyendo la Biblia archivo | Coalición por el Evangelio» → lo de antes de «|»
            fuente.nombre = fuente.nombre or (Dev.plano(feed.titulo):gsub("%s*|.*$", ""))
            local lista = Devocionales.fuentes()
            lista[#lista + 1] = fuente
            Devocionales.guardarFuentes(lista)
            self:rehacer()
            UIManager:show(InfoMessage:new{ text = "Fuente añadida: " .. fuente.nombre .. "\n(" .. #feed.entradas .. " días en el feed)", timeout = 3 })
        end)
    end)
end

--- Fuentes sugeridas: las que faltan en la lista; tocar una la añade.
function Pantalla:elegirSugerida()
    local dialogo
    local filas = {}
    for _, s in ipairs(Devocionales.sugeridasQueFaltan()) do
        filas[#filas + 1] = { { text = s.nombre .. " · " .. s.autor, align = "left", callback = function()
            UIManager:close(dialogo)
            local lista = Devocionales.fuentes()
            lista[#lista + 1] = { nombre = s.nombre, autor = s.autor, url = s.url }
            Devocionales.guardarFuentes(lista)
            self:rehacer()
        end } }
    end
    dialogo = ButtonDialog:new{ title = "Fuentes sugeridas", title_align = "center", buttons = filas }
    UIManager:show(dialogo)
end

--- «Editar fuentes…»: con una sola fuente abre su editor; con varias, pregunta cuál.
function Pantalla:editarFuentes()
    local fuentes = Devocionales.fuentes()
    if #fuentes == 1 then return self:editarFuente(1) end
    local dialogo
    local filas = {}
    for i, f in ipairs(fuentes) do
        filas[#filas + 1] = { { text = f.nombre, callback = function()
            UIManager:close(dialogo)
            self:editarFuente(i)
        end } }
    end
    dialogo = ButtonDialog:new{ title = "¿Qué fuente quieres editar?", title_align = "center", buttons = filas }
    UIManager:show(dialogo)
end

function Pantalla:editarFuente(indice)
    UIManager:show((self.Editor or Devocionales.Editor):new{ indice = indice, lista = self })
end

function Pantalla:onShow()
    UIManager:setDirty(self, "flashui")
    return true
end

function Pantalla:onCloseWidget()
    UIManager:setDirty(nil, "flashui")
end

function Pantalla:onClose()
    UIManager:close(self)
    return true
end

Devocionales.Pantalla = Pantalla

--- Editar una fuente ----------------------------------------------------------------------
-- Nombre, autor, dirección del feed, cuántos días se guardan, el orden en la lista, comprobar el
-- feed, borrar lo guardado y quitar la fuente.

--- Corta un texto (UTF-8) a n letras con «…».
local function corto(s, n)
    s = tostring(s or "")
    local letras = {}
    for c in s:gmatch("[^\128-\191][\128-\191]*") do letras[#letras + 1] = c end
    if #letras <= n then return s end
    return table.concat(letras, "", 1, n - 1) .. "…"
end

local function dominio(url)
    local d = (url or ""):match("^%a+://([^/]+)") or url or ""
    return (d:gsub("^www%.", ""))
end

local function limpio(s)
    return ((s or ""):gsub("^%s+", ""):gsub("%s+$", ""))
end

local Editor = InputContainer:extend{
    name = "bsh_devocional_fuente",
    covers_fullscreen = true,
    indice = nil, lista = nil,
    sin_cerrar = false, -- sin el ‹ de la barra (Kindle 3: se vuelve con Back)
}

function Editor:init()
    self.dimen = Geom:new{ x = 0, y = 0, w = Screen:getWidth(), h = Screen:getHeight() }
    if Device:hasKeys() then self.key_events.Close = { { Input.group.Back } } end
    self:construir()
end

function Editor:fuente()
    return Devocionales.fuentes()[self.indice]
end

--- Cambia la fuente con cambio(fuente, lista), la guarda y rehace esta pantalla y la lista.
function Editor:cambiar(cambio)
    local fuentes = Devocionales.fuentes()
    if not fuentes[self.indice] then return end
    cambio(fuentes[self.indice], fuentes)
    Devocionales.guardarFuentes(fuentes)
    self:rehacer()
    if self.lista then self.lista:rehacer() end
end

function Editor:construir()
    local screen_w, screen_h = Screen:getWidth(), Screen:getHeight()
    local relleno = Size.padding.large
    local f = self:fuente() or {}
    local total = #Devocionales.fuentes()
    local barra = UI.barra{
        texto = "Editar fuente",
        show_parent = self,
        izquierda = not self.sin_cerrar and { { icono = "chevron.left", callback = function() self:onClose() end } } or nil,
    }
    local filas = VerticalGroup:new{ align = "left", barra }
    self.filas_menu = {}
    local function seccion(texto)
        filas[#filas + 1] = FrameContainer:new{ padding = relleno, bordersize = 0,
            TextWidget:new{ text = texto, face = Font:getFace("x_smallinfofont"), fgcolor = Blitbuffer.COLOR_DARK_GRAY } }
    end
    local function linea()
        filas[#filas + 1] = LineWidget:new{ dimen = Geom:new{ w = screen_w, h = Size.line.medium }, background = Blitbuffer.COLOR_GRAY }
    end
    local function fila(icono, texto, valor, callback, deshabilitada)
        local w = UI.FilaMenu:new{ icono = ICONOS[icono], texto = texto, numero = valor, ancho = screen_w,
            callback = callback, deshabilitada = deshabilitada }
        filas[#filas + 1] = w
        self.filas_menu[#self.filas_menu + 1] = w
    end

    seccion("Datos")
    fila("editar", "Nombre", corto(f.nombre, 22), function() self:editarNombre() end)
    fila("autor", "Autor", f.autor and f.autor ~= "" and corto(f.autor, 22) or "—", function() self:editarAutor() end)
    fila("enlace", "Dirección del feed", corto(dominio(f.url), 30), function() self:editarDireccion() end)
    linea()
    seccion("Opciones")
    local guardados = #Devocionales.diasGuardados(f)
    fila("dias", "Días que se guardan", tostring(Devocionales.maxDias(f)), function() self:elegirDias() end)
    fila("comprobar", "Comprobar el feed", nil, function() self:comprobar() end)
    fila("subir", "Subir en la lista", nil, function() self:mover(-1) end, self.indice <= 1)
    fila("bajar", "Bajar en la lista", nil, function() self:mover(1) end, self.indice >= total)
    linea()
    seccion("Guardado")
    fila("borrar", "Borrar los días guardados", tostring(guardados), function() self:borrarDias() end, guardados == 0)
    fila("quitar", "Quitar esta fuente", nil, function() self:quitar() end)
    linea()
    filas[#filas + 1] = FrameContainer:new{ padding = relleno, bordersize = 0,
        TextBoxWidget:new{ text = f.url or "", face = Font:getFace("x_smallinfofont"),
            fgcolor = Blitbuffer.COLOR_DARK_GRAY, width = screen_w - 2 * relleno } }

    self[1] = FrameContainer:new{
        width = screen_w, height = screen_h,
        background = Blitbuffer.COLOR_WHITE, bordersize = 0, padding = 0, margin = 0,
        filas,
    }
end

function Editor:rehacer()
    self:free()
    self:construir()
    UIManager:setDirty(self, "ui")
end

--- Pide un texto (un campo) y llama a listo(texto).
function Editor:pedirTexto(titulo, texto, pista, listo)
    local InputDialog = require("ui/widget/inputdialog")
    local dialogo
    dialogo = InputDialog:new{
        title = titulo,
        input = texto or "",
        input_hint = pista,
        buttons = { {
            { text = "Cancelar", id = "close", callback = function() UIManager:close(dialogo) end },
            { text = "Guardar", is_enter_default = true, callback = function()
                local nuevo = limpio(dialogo:getInputText())
                UIManager:close(dialogo)
                listo(nuevo)
            end },
        } },
    }
    UIManager:show(dialogo)
    dialogo:onShowKeyboard()
end

function Editor:editarNombre()
    local f = self:fuente()
    self:pedirTexto("Nombre de la fuente", f.nombre, "Leyendo la Biblia", function(nombre)
        if nombre == "" then
            return UIManager:show(InfoMessage:new{ text = "El nombre no puede quedar vacío." })
        end
        self:cambiar(function(x) x.nombre = nombre end)
    end)
end

function Editor:editarAutor()
    local f = self:fuente()
    self:pedirTexto("Autor o sitio", f.autor, "Opcional", function(autor)
        self:cambiar(function(x) x.autor = autor ~= "" and autor or nil end)
    end)
end

--- Nueva dirección: se comprueba descargando el feed; lo guardado pasa a la carpeta nueva.
function Editor:editarDireccion()
    local f = self:fuente()
    self:pedirTexto("Dirección del feed (RSS)", f.url, "https://…/feed/", function(url)
        if url == f.url then return end
        if not url:match("^https?://") then
            return UIManager:show(InfoMessage:new{ text = "La dirección debe empezar con http:// o https://" })
        end
        for i, otra in ipairs(Devocionales.fuentes()) do
            if i ~= self.indice and otra.url == url then
                return UIManager:show(InfoMessage:new{ text = "Esa dirección ya es de la fuente «" .. otra.nombre .. "»." })
            end
        end
        Devocionales.conRed(function()
            Devocionales.conAviso("Comprobando el feed…", function()
                local vieja = { url = f.url }
                local feed, err = Devocionales.descargarFeed{ url = url }
                if not feed then
                    return UIManager:show(InfoMessage:new{ text = "No se cambió la dirección:\n" .. tostring(err) })
                end
                -- los días guardados se mudan a la carpeta de la dirección nueva
                local antes, despues = Devocionales.carpeta(vieja), Devocionales.carpeta{ url = url }
                crearCarpetas(despues)
                for _, n in ipairs(Devocionales.diasGuardados(vieja)) do
                    os.rename(antes .. "/" .. n, despues .. "/" .. n)
                end
                Devocionales.borrarGuardado(vieja, true)
                self:cambiar(function(x) x.url = url end)
                UIManager:show(InfoMessage:new{ text = "Dirección cambiada.\n(" .. #feed.entradas .. " días en el feed)", timeout = 3 })
            end)
        end)
    end)
end

function Editor:elegirDias()
    local f = self:fuente()
    local actual = Devocionales.maxDias(f)
    local dialogo
    local filas = {}
    for _, n in ipairs(Devocionales.OPCIONES_DIAS) do
        filas[#filas + 1] = { { text = (n == actual and "✓ " or "") .. n .. " días", callback = function()
            UIManager:close(dialogo)
            self:cambiar(function(x) x.max_dias = n ~= Devocionales.MAX_DIAS and n or nil end)
            Devocionales.podar(self:fuente())
            self:rehacer()
        end } }
    end
    dialogo = ButtonDialog:new{ title = "Días que se guardan para leer sin conexión\n(los más viejos se borran)",
        title_align = "center", buttons = filas }
    UIManager:show(dialogo)
end

--- Descarga el feed y dice cuántos días trae y el más reciente.
function Editor:comprobar()
    local f = self:fuente()
    Devocionales.conRed(function()
        Devocionales.conAviso("Comprobando el feed…", function()
            local feed, err = Devocionales.descargarFeed(f)
            if not feed then
                return UIManager:show(InfoMessage:new{ text = "El feed no responde:\n" .. tostring(err) })
            end
            local primera = feed.entradas[1]
            UIManager:show(InfoMessage:new{ text = "El feed funciona.\n" .. #feed.entradas .. " días; el más reciente:\n"
                .. (primera and Dev.fechaTexto(primera.fecha) .. "\n" .. primera.titulo or "—") })
        end)
    end)
end

function Editor:mover(paso)
    local destino = self.indice + paso
    local fuentes = Devocionales.fuentes()
    if destino < 1 or destino > #fuentes then return end
    fuentes[self.indice], fuentes[destino] = fuentes[destino], fuentes[self.indice]
    Devocionales.guardarFuentes(fuentes)
    self.indice = destino
    self:rehacer()
    if self.lista then self.lista:rehacer() end
end

function Editor:borrarDias()
    local f = self:fuente()
    local n = #Devocionales.diasGuardados(f)
    if n == 0 then return end
    UIManager:show(ConfirmBox:new{
        text = "¿Borrar los " .. n .. " días guardados de «" .. f.nombre .. "»?\nSe pueden volver a descargar.",
        ok_text = "Borrar",
        ok_callback = function()
            Devocionales.borrarGuardado(f)
            self:rehacer()
            if self.lista then self.lista:rehacer() end
        end,
    })
end

function Editor:quitar()
    local f = self:fuente()
    UIManager:show(ConfirmBox:new{
        text = "¿Quitar la fuente «" .. f.nombre .. "»?\nSe borran también sus días guardados.",
        ok_text = "Quitar",
        ok_callback = function()
            local fuentes = Devocionales.fuentes()
            table.remove(fuentes, self.indice)
            Devocionales.guardarFuentes(fuentes)
            Devocionales.borrarGuardado(f, true)
            UIManager:close(self)
            if self.lista then self.lista:rehacer() end
        end,
    })
end

function Editor:onShow()
    UIManager:setDirty(self, "flashui")
    return true
end

function Editor:onCloseWidget()
    UIManager:setDirty(nil, "flashui")
end

function Editor:onClose()
    UIManager:close(self)
    return true
end

Devocionales.Editor = Editor

return Devocionales
