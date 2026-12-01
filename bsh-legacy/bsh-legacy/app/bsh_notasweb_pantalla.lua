--[[--
Pantalla del Kindle mientras se editan las notas desde el navegador (K3, K4, K5 y, si hay táctil,
también con un botón). Enciende el Wi-Fi si hace falta, el servidor (bsh_notasweb_servidor) y
muestra en una tarjeta redondeada la dirección y el código. Back cierra la sesión; la página web
también puede cerrarla («Cerrar sesión»).

    UIManager:show(Pantalla:new{
        almacen = Notas.carpeta(ruta) o Notas.usuario(usuario),   -- bsh_notasweb_notas
        idioma = "es" | "en",
        marca = "Nombre de la app",           -- (opcional) título en el Kindle y en la página
        temporal = carpeta,                    -- para el .docx mientras se convierte
        al_cerrar = function(guardadas) … end, -- (opcional) ya cerrada; guardadas: notas guardadas
    })

No se repinta la pantalla entera para cada aviso («Guardada: …»): en el K3 un pintado completo en
Lua tarda 1–2 s. Solo se pinta la franja del aviso y se refresca esa zona con "ui", sin destello.
Mientras la sesión está abierta el Kindle no se duerme (powerd preventScreenSaver) ni entra en
standby; al cerrar se deja como estaba.
--]]--

local Blitbuffer = require("ffi/blitbuffer")
local Button = require("ui/widget/button")
local CenterContainer = require("ui/widget/container/centercontainer")
local ConfirmBox = require("ui/widget/confirmbox")
local Device = require("device")
local Font = require("ui/font")
local FrameContainer = require("ui/widget/container/framecontainer")
local Geom = require("ui/geometry")
local InfoMessage = require("ui/widget/infomessage")
local InputContainer = require("ui/widget/container/inputcontainer")
local Size = require("ui/size")
local TextBoxWidget = require("ui/widget/textboxwidget")
local UIManager = require("ui/uimanager")
local VerticalGroup = require("ui/widget/verticalgroup")
local VerticalSpan = require("ui/widget/verticalspan")
local Widget = require("ui/widget/widget")
local logger = require("logger")
local Notas = require("bsh_notasweb_notas")
local Servidor = require("bsh_notasweb_servidor")
local Textos = require("bsh_notasweb_textos")
local Input = Device.input
local Screen = Device.screen

local ESPERA_WIFI = 60

--- Franja de alto fijo con un texto centrado. Recuerda dónde se pintó para repintarse sola.
local Zona = Widget:extend{ width = 100, height = 40, contenido = nil }

function Zona:getSize()
    return Geom:new{ w = self.width, h = self.height }
end

function Zona:paintTo(bb, x, y)
    self.dimen = Geom:new{ x = x, y = y, w = self.width, h = self.height }
    bb:paintRect(x, y, self.width, self.height, Blitbuffer.COLOR_WHITE)
    local c = self.contenido
    if c then
        local t = c:getSize()
        c:paintTo(bb, x + math.floor((self.width - t.w) / 2), y + math.floor((self.height - t.h) / 2))
    end
end

function Zona:free()
    if self.contenido and self.contenido.free then self.contenido:free() end
end

local Pantalla = InputContainer:extend{
    name = "bsh_notasweb",
    covers_fullscreen = true,
    almacen = nil,
    idioma = "en",
    marca = nil,
    temporal = nil,
    al_cerrar = nil,
}

function Pantalla:init()
    self.T = Textos.para(self.idioma)
    self.marca = self.marca or self.T.marca
    self.dimen = Geom:new{ x = 0, y = 0, w = Screen:getWidth(), h = Screen:getHeight() }
    if Device:hasKeys() then self.key_events.Cerrar = { { Input.group.Back } } end
    self.tactil = Device.isTouchDevice and Device:isTouchDevice() or false
    self.estado = self.T.conectando_wifi
    self.sesion = Notas.sesion{
        almacen = self.almacen, textos = self.T,
        importar = function(ruta, nombre) return require("bsh_word").leer(ruta, nombre) end,
        al_evento = function(texto) self:mostrar(texto) end,
        al_cerrar = function() UIManager:nextTick(function() self:cerrar() end) end,
    }
    self.servidor = Servidor.nuevo{ editor_web = self.sesion, idioma = self.idioma, marca = self.marca,
        temporal = self.temporal, al_evento = function(texto) self:mostrar(texto) end }
    self:construir()
end

local function texto(t, tam, negrita, color, ancho)
    return TextBoxWidget:new{ text = t, face = Font:getFace("cfont", tam), bold = negrita, width = ancho,
        alignment = "center", fgcolor = color }
end

local function espacio(n) return VerticalSpan:new{ width = Screen:scaleBySize(n or 24) } end

function Pantalla:construir()
    local T = self.T
    local screen_w, screen_h = Screen:getWidth(), Screen:getHeight()
    local ancho = screen_w - 6 * Screen:scaleBySize(10)
    local gris = Blitbuffer.COLOR_DARK_GRAY
    local borde = Size.border and Size.border.thick or Screen:scaleBySize(2)
    local cuerpo = VerticalGroup:new{ align = "center" }
    cuerpo[#cuerpo + 1] = texto(self.marca, 26, true, nil, ancho)
    cuerpo[#cuerpo + 1] = espacio(6)
    cuerpo[#cuerpo + 1] = texto(T.instrucciones, 16, false, gris, ancho)
    cuerpo[#cuerpo + 1] = espacio(2)
    cuerpo[#cuerpo + 1] = texto(self.almacen.carpeta_texto or "", 16, true, gris, ancho)
    cuerpo[#cuerpo + 1] = espacio(24)
    if self.direccion then
        -- tarjeta redondeada con la dirección y el código, como la de recibir por Wi-Fi
        local relleno = Screen:scaleBySize(18)
        local interior = ancho - 2 * relleno - 2 * borde
        cuerpo[#cuerpo + 1] = FrameContainer:new{
            bordersize = borde, radius = Screen:scaleBySize(18), padding = relleno,
            background = Blitbuffer.COLOR_WHITE,
            VerticalGroup:new{ align = "center",
                texto(T.abre, 17, false, gris, interior),
                espacio(8),
                texto(self.direccion, 28, true, nil, interior),
                espacio(18),
                texto(T.codigo, 17, false, gris, interior),
                espacio(4),
                texto(self.servidor.pin, 40, true, nil, interior),
            },
        }
        cuerpo[#cuerpo + 1] = espacio(18)
        cuerpo[#cuerpo + 1] = texto(T.pausa, 16, false, gris, ancho)
    end
    -- la franja de avisos: lo último que pasó en el navegador (se repinta sola)
    self.ancho_aviso = ancho
    self.zona = Zona:new{ width = ancho, height = Screen:scaleBySize(64),
        contenido = self:textoAviso() }
    cuerpo[#cuerpo + 1] = espacio(12)
    cuerpo[#cuerpo + 1] = self.zona
    if self.tactil then
        local alto = Screen:scaleBySize(52)
        cuerpo[#cuerpo + 1] = espacio(18)
        cuerpo[#cuerpo + 1] = Button:new{
            text = T.cerrar_boton, width = math.floor(screen_w * 0.5),
            radius = math.floor(alto / 2), bordersize = borde,
            padding_v = Screen:scaleBySize(12),
            text_font_size = 20, text_font_bold = true,
            show_parent = self, callback = function() self:cerrar() end,
        }
    else
        cuerpo[#cuerpo + 1] = espacio(12)
        cuerpo[#cuerpo + 1] = texto(T.cerrar_tecla, 16, false, gris, ancho)
    end
    self[1] = FrameContainer:new{
        width = screen_w, height = screen_h, background = Blitbuffer.COLOR_WHITE,
        bordersize = 0, padding = 0, margin = 0,
        CenterContainer:new{ dimen = Geom:new{ w = screen_w, h = screen_h }, cuerpo },
    }
end

function Pantalla:textoAviso()
    local t = self.direccion and (self.ultimo or "") or self.estado
    if t == "" then return nil end
    return texto(t, 19, self.direccion ~= nil, nil, self.ancho_aviso)
end

--- Rehace toda la pantalla (al conectar). Un solo pintado completo.
function Pantalla:rehacer()
    if self.cerrada then return end
    self:free()
    self:construir()
    UIManager:setDirty(self, "ui")
end

--- Muestra un aviso en la franja: solo se pinta y se refresca esa zona.
function Pantalla:mostrar(t)
    if self.cerrada then return end
    self.ultimo = t
    local zona = self.zona
    if zona.contenido and zona.contenido.free then zona.contenido:free() end
    zona.contenido = self:textoAviso()
    local arriba = UIManager.getTopmostVisibleWidget and UIManager:getTopmostVisibleWidget()
    if zona.dimen and arriba == self then
        zona:paintTo(Screen.bb, zona.dimen.x, zona.dimen.y)
        local d = zona.dimen
        UIManager:setDirty(nil, function() return "ui", Geom:new{ x = d.x, y = d.y, w = d.w, h = d.h } end)
    else
        UIManager:setDirty(self, "ui")
    end
end

--- Que el Kindle no se duerma mientras se edita desde el navegador (como keepalive.koplugin).
function Pantalla:mantenerDespierto(si)
    if si then
        if UIManager.preventStandby then UIManager:preventStandby() end
        self.sin_standby = true
        if Device:isKindle() then
            local antes = "0"
            local p = io.popen("lipc-get-prop com.lab126.powerd preventScreenSaver 2>/dev/null")
            if p then
                antes = (p:read("*a") or ""):match("%d") or "0"
                p:close()
            end
            self.salvapantallas_antes = antes
            os.execute("lipc-set-prop com.lab126.powerd preventScreenSaver 1")
        end
    else
        if self.sin_standby and UIManager.allowStandby then UIManager:allowStandby() end
        self.sin_standby = nil
        if self.salvapantallas_antes then
            os.execute("lipc-set-prop com.lab126.powerd preventScreenSaver " .. self.salvapantallas_antes)
            self.salvapantallas_antes = nil
        end
    end
end

--- Enciende el servidor; si el Wi-Fi está apagado, pregunta (Cancelar cierra).
function Pantalla:encender()
    local T = self.T
    local function iniciar()
        if self.cerrada or self.servidor.tcp then return end
        if self.almacen.preparar then
            local ok, err = self.almacen:preparar()
            if not ok then return self:cerrar(T.sin_servidor .. tostring(err)) end
        end
        local ok, err = self.servidor:iniciar()
        if not ok then return self:cerrar(T.sin_servidor .. tostring(err)) end
        self.direccion = self.servidor:direccion()
        self:mantenerDespierto(true)
        self:rehacer()
    end
    local ok, NetworkMgr = pcall(require, "ui/network/manager")
    if not ok or not NetworkMgr or NetworkMgr:isConnected() then return iniciar() end
    UIManager:show(ConfirmBox:new{
        text = T.pregunta_wifi,
        ok_text = T.encender,
        cancel_text = T.cancelar,
        ok_callback = function()
            local bien, resultado = pcall(NetworkMgr.turnOnWifiAndWaitForConnection, NetworkMgr, iniciar)
            if not bien or resultado == false then return self:cerrar(T.sin_wifi) end
            UIManager:scheduleIn(ESPERA_WIFI, function()
                if not self.cerrada and not self.servidor.tcp then self:cerrar(T.sin_red) end
            end)
        end,
        cancel_callback = function() self:cerrar() end,
    })
end

--- Cierra la sesión: apaga el servidor y muestra un aviso (o el texto de error dado).
function Pantalla:cerrar(aviso)
    if self.cerrada then return end
    if not aviso and self.direccion then
        local n = self.sesion.guardadas
        aviso = n > 0 and Textos.poner(self.T.cerrada_cambios, n) or self.T.cerrada
    end
    self.aviso_final = aviso
    UIManager:close(self, "full")
end

function Pantalla:onShow()
    UIManager:setDirty(self, "full")
    UIManager:nextTick(function() self:encender() end)
    return true
end

function Pantalla:onCerrar()
    self:cerrar()
    return true
end

function Pantalla:onCloseWidget()
    if self.cerradaYa then return end
    self.cerradaYa = true
    self.cerrada = true
    self.sesion.cerrada = true
    local ok, err = pcall(self.servidor.detener, self.servidor)
    if not ok then logger.warn("[notasweb] al detener el servidor:", err) end
    self:mantenerDespierto(false)
    if self.aviso_final then UIManager:show(InfoMessage:new{ text = self.aviso_final, timeout = 3 }) end
    if self.al_cerrar then
        local guardadas = self.sesion.guardadas
        UIManager:nextTick(function() self.al_cerrar(guardadas) end)
    end
end

return Pantalla
