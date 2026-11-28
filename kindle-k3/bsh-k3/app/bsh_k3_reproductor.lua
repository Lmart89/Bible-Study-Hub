--[[--
BSH - K3: pantallas de la música (diseño «Reproductor BSH K3»): el reproductor y la lista de
canciones de music/. Botones redondeados, píldoras y tarjetas suaves, en grises que la tinta
electrónica distingue. La música la lleva bsh_k3_musica; aquí solo se muestra y se pide.

    Reproductor:new{ app = App }   ahora suena: pista, progreso, 5 botones, «A continuación»
    Canciones:new{ app = App }     lista de music/ con «Todo» y «Aleatorio»

Reproductor: ◀ ▶ mueven el foco entre los botones, ▲ ▼ bajan a «A continuación», Press acciona,
las teclas de página cambian de canción, Menu abre las opciones y Back vuelve (la música sigue).
Canciones: ▲ ▼ eligen, Press reproduce, teclas de página pasan de página, Back vuelve.

La barra de arriba es la de bsh_k3_visor (menú, título, ♪, hora, Wi-Fi y batería). El progreso se
redibuja solo en su zona y como mucho cada 30 s, para no cansar la pantalla.
--]]--

local Blitbuffer = require("ffi/blitbuffer")
local BottomContainer = require("ui/widget/container/bottomcontainer")
local ButtonDialog = require("ui/widget/buttondialog")
local CenterContainer = require("ui/widget/container/centercontainer")
local Device = require("device")
local Font = require("ui/font")
local FrameContainer = require("ui/widget/container/framecontainer")
local Geom = require("ui/geometry")
local HorizontalGroup = require("ui/widget/horizontalgroup")
local HorizontalSpan = require("ui/widget/horizontalspan")
local InfoMessage = require("ui/widget/infomessage")
local InputContainer = require("ui/widget/container/inputcontainer")
local InputDialog = require("ui/widget/inputdialog")
local LeftContainer = require("ui/widget/container/leftcontainer")
local OverlapGroup = require("ui/widget/overlapgroup")
local ProgressWidget = require("ui/widget/progresswidget")
local RightContainer = require("ui/widget/container/rightcontainer")
local TextBoxWidget = require("ui/widget/textboxwidget")
local TextWidget = require("ui/widget/textwidget")
local UIManager = require("ui/uimanager")
local VerticalGroup = require("ui/widget/verticalgroup")
local VerticalSpan = require("ui/widget/verticalspan")
local Mp3 = require("bsh_k3_mp3")
local Musica = require("bsh_k3_musica")
local Visor = require("bsh_k3_visor")
local Input = Device.input
local Screen = Device.screen
local ffi_ok, ffi = pcall(require, "ffi")

local NEGRO, BLANCO = Blitbuffer.COLOR_BLACK, Blitbuffer.COLOR_WHITE
local FOCO = Blitbuffer.COLOR_GRAY_B      -- el gris del foco, como el sombreado de los visores
local PILDORA = Blitbuffer.COLOR_GRAY_D   -- fondo de las píldoras
local TARJETA = Blitbuffer.COLOR_GRAY_E   -- fondo de las tarjetas
local TENUE = Blitbuffer.COLOR_GRAY_5     -- texto secundario

local I = {
    musica = "\u{F001}", play = "\u{F04B}", pausa = "\u{F04C}", detener = "\u{F04D}",
    anterior = "\u{F048}", siguiente = "\u{F051}", volumen = "\u{F028}", reloj = "\u{F017}",
    aleatorio = "\u{F074}", repetir = "\u{F01E}", lista = "\u{F03A}", ir = "\u{F04E}", teclas = "\u{F11C}",
}

local function px(n) return Screen:scaleBySize(n) end

local function texto(t, tam, o)
    o = o or {}
    return TextWidget:new{ text = t, face = Font:getFace("cfont", tam), bold = o.negrita,
        fgcolor = o.color or NEGRO, max_width = o.max }
end

---------------------------------------------------------------- iconos SVG
-- Los botones y la portada son SVG (app/iconos/rep_*.svg). En el K3 un círculo o una píldora dibujados
-- con FrameContainer se pintan punto a punto en Lua (~0,5 s cada botón); un SVG lo rasteriza NanoSVG
-- (en C) una sola vez, se aplana sobre el fondo en el formato de la pantalla y se guarda aquí; cada
-- pintado después es copiar sus bytes fila a fila. Si un SVG no se puede usar, queda el dibujo de antes.

local DIR_APP = (debug.getinfo(1, "S").source or ""):match("^@(.*)[/\\]") or "."
local DIR_ICONOS = DIR_APP .. "/iconos/"
local planos = {} -- "nombre|w|h|fondo|impar" → búfer listo para copiar (false si falló)

--- El icono aplanado sobre `fondo`, del tipo de la pantalla. impar: empieza un píxel antes (para
-- copiar bytes enteros en un búfer de 4 bits cuando x es impar); el ancho, siempre par.
local function plano(nombre, w, h, fondo, impar)
    local clave = table.concat({ nombre, w, h, fondo.a or 0, impar and 1 or 0 }, "|")
    local p = planos[clave]
    if p ~= nil then return p or nil end
    planos[clave] = false
    if not Screen.bb or not ffi_ok then return nil end
    local ok, svg = pcall(function()
        return require("ui/renderimage"):renderSVGImageFile(DIR_ICONOS .. nombre .. ".svg", w, h)
    end)
    if not ok or not svg then
        require("logger").warn("[BSH-K3] música: icono sin pintar:", nombre, ok and "" or tostring(svg))
        return nil
    end
    local izq = impar and 1 or 0
    local ancho = w + izq
    ancho = ancho + ancho % 2
    local ok2, b = pcall(function()
        local b = Blitbuffer.new(ancho, h, Screen.bb:getType())
        b:fill(fondo)
        b:alphablitFrom(svg, izq, 0, 0, 0, w, h)
        return b
    end)
    pcall(function() svg:free() end)
    if not ok2 then return nil end
    planos[clave] = b
    return b
end

local Widget = require("ui/widget/widget")
local Icono = Widget:extend{ nombre = nil, w = 0, h = 0, fondo = BLANCO }

function Icono:getSize() return Geom:new{ w = self.w, h = self.h } end

function Icono:paintTo(bb, x, y)
    self.dimen = Geom:new{ x = x, y = y, w = self.w, h = self.h }
    local t = bb:getType()
    local div = (t == Blitbuffer.TYPE_BB4 and 2) or (t == Blitbuffer.TYPE_BB8 and 1) or nil
    local impar = div == 2 and x % 2 == 1
    local p = plano(self.nombre, self.w, self.h, self.fondo, impar)
    if not p then return end
    local x0 = impar and x - 1 or x
    if div and p:getType() == t and bb:getRotation() == 0 and bb:getInverse() == 0 and p:getInverse() == 0
        and x0 >= 0 and y >= 0 and y + p.h <= bb.h and (x0 + p.w) / div <= bb.stride then
        -- copia directa, fila a fila
        local nb = p.w / div
        local dst = ffi.cast("uint8_t *", bb.data) + y * bb.stride + x0 / div
        local src = ffi.cast("uint8_t *", p.data)
        for r = 0, p.h - 1 do ffi.copy(dst + r * bb.stride, src + r * p.stride, nb) end
    else
        bb:blitFrom(p, x0, y, 0, 0, p.w, p.h)
    end
end

--- Un icono SVG de w×h sobre `fondo`, o `respaldo()` (el dibujo de antes) si no se puede usar.
local function icono(nombre, w, h, fondo, respaldo)
    if Screen.bb and plano(nombre, w, h, fondo or BLANCO, false) then
        return Icono:new{ nombre = nombre, w = w, h = h, fondo = fondo or BLANCO }
    end
    return respaldo()
end

--- Píldora: texto en un fondo redondeado (o con borde).
local function pildora(t, o)
    o = o or {}
    return FrameContainer:new{
        background = o.fondo or PILDORA, bordersize = o.borde or 0, color = NEGRO,
        radius = px(14), padding = 0,
        padding_left = px(12), padding_right = px(12), padding_top = px(3), padding_bottom = px(3),
        texto(t, o.tam or 15, { negrita = true, color = o.color }),
    }
end

--- Fila «izquierda … derecha» de un ancho fijo.
local function extremos(izq, der, ancho)
    local h = math.max(izq:getSize().h, der:getSize().h)
    return OverlapGroup:new{
        dimen = Geom:new{ w = ancho, h = h },
        LeftContainer:new{ dimen = Geom:new{ w = ancho, h = h }, izq },
        RightContainer:new{ dimen = Geom:new{ w = ancho, h = h }, der },
    }
end

local function centrado(w, ancho)
    return CenterContainer:new{ dimen = Geom:new{ w = ancho, h = w:getSize().h }, w }
end

--- Lista de opciones con ✓ en la actual (una por fila).
local function elegir(titulo, opciones)
    local dialogo
    local filas = {}
    for _, o in ipairs(opciones) do
        filas[#filas + 1] = { { text = (o.actual and "✓ " or "") .. o.texto, callback = function()
            UIManager:close(dialogo)
            o.al_tocar()
        end } }
    end
    filas[#filas + 1] = { { text = "Cancelar", callback = function() UIManager:close(dialogo) end } }
    dialogo = ButtonDialog:new{ title = titulo, title_align = "center", buttons = filas }
    UIManager:show(dialogo)
end

local TEXTO_REPETIR = { todo = "todo", una = "una canción", no = "no" }

local M = {} -- lo que exporta el módulo (abajo: Reproductor, Canciones, menu, abrir)

---------------------------------------------------------------- base de las dos pantallas

local Pantalla = InputContainer:extend{
    covers_fullscreen = true,
    titulo = "Música",
    app = nil,
}
-- la barra de arriba, igual que en los visores
Pantalla.barra = Visor.barra
Pantalla.grupoEstado = Visor.grupoEstado
Pantalla.programarEstado = Visor.programarEstado

--- La hora, el Wi-Fi y la batería (solo esa esquina); la copia de la pantalla se pone al día, para
-- que al volver de un menú no reaparezca la hora vieja.
function Pantalla:actualizarEstado()
    local antes = self.texto_estado
    Visor.actualizarEstado(self)
    if self.copia_ok and self.texto_estado ~= antes and UIManager:getNthTopWidget() == self then
        self:guardarCopia()
    end
end

function Pantalla:init()
    self.dimen = Geom:new{ x = 0, y = 0, w = Screen:getWidth(), h = Screen:getHeight() }
    if Device:hasKeys() then
        self.key_events.Cerrar = { { Input.group.Back } }
        self.key_events.Menu = { { "Menu" } }
        self.key_events.PaginaSiguiente = { { Input.group.PgFwd } }
        self.key_events.PaginaAnterior = { { Input.group.PgBack } }
        self.key_events.Arriba = { { "Up" } }
        self.key_events.Abajo = { { "Down" } }
        self.key_events.Izquierda = { { "Left" } }
        self.key_events.Derecha = { { "Right" } }
        self.key_events.Activar = { { "Press" } }
    end
    self.oyente = function(cambio) if not self.cerrado then self:alCambiar(cambio) end end
    Musica.escuchar(self.oyente)
    self:construir()
end

--- La pantalla entera: barra, contenido arriba y una línea de ayuda abajo.
function Pantalla:armar(contenido, pie)
    local w, h = Screen:getWidth(), Screen:getHeight()
    local barra = self:barra(w)
    self.alto_barra = barra:getSize().h
    self[1] = FrameContainer:new{
        width = w, height = h, background = BLANCO, bordersize = 0, padding = 0, margin = 0,
        OverlapGroup:new{
            dimen = Geom:new{ w = w, h = h },
            VerticalGroup:new{ align = "center", barra, contenido },
            BottomContainer:new{ dimen = Geom:new{ w = w, h = h }, pie },
        },
    }
end

function Pantalla:redibujar()
    self.copia_ok = false
    self:construir()
    UIManager:setDirty(self, "ui")
end

--- Copia de la pantalla ya pintada. Al cerrar algo que estaba encima (el menú de opciones, un aviso,
-- el reposo) KOReader vuelve a pintar la pantalla entera (~2,5 s en el K3); si nada cambió mientras
-- tanto, basta con volver a poner esta copia (un memcpy de 240 KB). Cualquier cambio de contenido
-- con algo encima, o un redibujado, la invalida (copia_ok = false).
function Pantalla:guardarCopia()
    local bb = Screen.bb
    if not bb or not ffi_ok then return end
    local tam = bb.stride * bb.h
    if not self.copia or self.copia_tam ~= tam then
        if self.copia then pcall(function() self.copia:free() end) end
        local ok, c = pcall(bb.copy, bb)
        self.copia, self.copia_tam = ok and c or nil, tam
    else
        ffi.copy(self.copia.data, bb.data, tam)
    end
    self.copia_ok = self.copia ~= nil
end

function Pantalla:soltarCopia()
    if self.copia then pcall(function() self.copia:free() end) end
    self.copia, self.copia_ok = nil, false
end

--- Vuelve a pintar solo un marco (progreso, botones, volumen) con contenido nuevo. En el K3 la
-- pantalla se pinta en Lua, píxel a píxel (sin el pintado en C de los Kindle nuevos): pintar la
-- pantalla entera cuesta segundos, una zona pequeña casi nada. Si hay algo encima (un aviso, un
-- menú), solo se cambia el contenido: se verá cuando se vuelva a pintar la pantalla.
-- fondo: el color de lo que hay detrás del marco (blanco, o el gris de una tarjeta).
-- Devuelve true si lo pintó (o si no hacía falta porque hay algo encima).
function Pantalla:repintarParte(marco, nuevo, fondo)
    if nuevo then marco[1] = nuevo end
    if self.cerrado or UIManager:getNthTopWidget() ~= self then
        self.copia_ok = false -- al volver hay que pintarla de verdad
        return true
    end
    local d = marco.dimen
    if not d or not d.x then return false end
    local zona = Geom:new{ x = d.x, y = d.y, w = d.w, h = d.h }
    if not Screen.bb then -- sin búfer de pantalla (pruebas): la pantalla entera, refrescando la zona
        UIManager:setDirty(self, function() return "ui", zona end)
        return true
    end
    Screen.bb:paintRect(zona.x, zona.y, zona.w, zona.h, fondo or BLANCO)
    marco:paintTo(Screen.bb, zona.x, zona.y)
    UIManager:setDirty(nil, function() return "ui", zona end)
    if self.copia_ok then self:guardarCopia() end
    return true
end

--- Envuelve un widget en un marco sin borde, para poder repintarlo solo (repintarParte).
local function marco(w)
    return FrameContainer:new{ bordersize = 0, padding = 0, margin = 0, w }
end


--- Diagnóstico: cuánto tarda en pintarse la pantalla entera (en el registro si pasa de 1 s).
function Pantalla:paintTo(bb, x, y)
    local entera = Screen.bb ~= nil and bb == Screen.bb and x == 0 and y == 0
    if entera and self.copia_ok and self.copia and self.copia_tam == bb.stride * bb.h then
        ffi.copy(bb.data, self.copia.data, self.copia_tam)
        -- la hora y la batería de la copia pueden ser viejas: la barra se pone al día enseguida
        UIManager:nextTick(function()
            if not self.cerrado and UIManager:getNthTopWidget() == self then
                self.texto_estado = nil -- que la repinte aunque no haya cambiado desde la última vez
                self:actualizarEstado()
                self:guardarCopia()
            end
        end)
        return
    end
    local time = require("ui/time")
    local t0 = time.now()
    InputContainer.paintTo(self, bb, x, y)
    local ms = time.to_ms(time.since(t0))
    if ms > 1000 then require("logger").info("[BSH-K3] música:", self.name, "pintada en", ms, "ms") end
    if entera then self:guardarCopia() end
end

function Pantalla:onCerrar()
    UIManager:close(self)
    return true
end

function Pantalla:onShow()
    UIManager:setDirty(self, "flashui")
    self:programarEstado()
    return true
end

function Pantalla:onCloseWidget()
    self.cerrado = true
    self:soltarCopia()

    Musica.olvidar(self.oyente)
    if self.reloj then UIManager:unschedule(self.reloj) end
    UIManager:setDirty(nil, "flashui")
end

---------------------------------------------------------------- reproductor

local Reproductor = Pantalla:extend{
    name = "bsh_k3_reproductor",
    titulo = "Música",
}

local BOTONES = { "anterior", "menos", "play", "mas", "siguiente" }

function Reproductor:construir()
    self.foco = self.foco or { zona = "botones", i = 3 }
    local w = Screen:getWidth()
    -- cabecera (portada y título) y «A continuación», cada una en su marco: al cambiar de canción
    -- se repintan solo ellas
    self.marco_cabecera = marco(self:cabecera())

    -- progreso: su propio marco, para redibujar solo esa zona
    self.marco_progreso = FrameContainer:new{
        bordersize = 0, padding = 0, width = w, height = px(56),
        self:grupoProgreso(),
    }

    -- los cinco botones: su propio marco, para redibujar solo la fila (foco, ▶ / ‖)
    local fila = self:filaBotones()
    self.marco_botones = FrameContainer:new{
        bordersize = 0, padding = 0, width = w, height = fila:getSize().h,
        fila,
    }

    -- píldoras de estado; la del volumen, de ancho fijo y en su marco (cambia con las teclas)
    self.marco_volumen = FrameContainer:new{ bordersize = 0, padding = 0, self:pildoraVolumen() }
    local chips = { self.marco_volumen,
        pildora("Repetir: " .. TEXTO_REPETIR[Musica.repetir()]),
        pildora("Aleatorio: " .. (Musica.aleatorio() and "sí" or "no")) }
    local falta = Musica.faltaApagar()
    if falta then chips[#chips + 1] = pildora("Se apaga en " .. falta .. " min", { fondo = BLANCO, borde = px(2) }) end
    local filas_chips = VerticalGroup:new{ align = "center" }
    local actual_fila = HorizontalGroup:new{ align = "center" }
    local ancho_fila = 0
    for _, ch in ipairs(chips) do
        local cw = ch:getSize().w
        if ancho_fila > 0 and ancho_fila + px(10) + cw > w - 2 * px(24) then
            filas_chips[#filas_chips + 1] = actual_fila
            filas_chips[#filas_chips + 1] = VerticalSpan:new{ width = px(8) }
            actual_fila, ancho_fila = HorizontalGroup:new{ align = "center" }, 0
        end
        if ancho_fila > 0 then actual_fila[#actual_fila + 1] = HorizontalSpan:new{ width = px(10) } end
        actual_fila[#actual_fila + 1] = ch
        ancho_fila = ancho_fila + (ancho_fila > 0 and px(10) or 0) + cw
    end
    filas_chips[#filas_chips + 1] = actual_fila

    self.marco_caja = marco(self:caja())

    local contenido = VerticalGroup:new{
        align = "center",
        VerticalSpan:new{ width = px(22) },
        self.marco_cabecera,
        VerticalSpan:new{ width = px(20) },
        self.marco_progreso,
        VerticalSpan:new{ width = px(14) },
        self.marco_botones,
        VerticalSpan:new{ width = px(22) },
        centrado(filas_chips, w),
        VerticalSpan:new{ width = px(20) },
        self.marco_caja,
    }
    local pie = FrameContainer:new{ bordersize = 0, padding = px(10),
        centrado(texto("◀ ▶ elegir · Press accionar · Menu opciones · Back: la música sigue", 13,
            { color = TENUE }), w - px(20)) }
    self:armar(contenido, pie)
end

--- Portada y título de la canción, a todo el ancho (siempre del mismo alto).
function Reproductor:cabecera()
    local w = Screen:getWidth()
    local margen = px(32)
    local c, indice = Musica.actual()
    local lista = Musica.canciones()
    -- portada redondeada (los MP3 de music/ no traen carátula) y el título
    local portada = icono("rep_portada", px(150), px(150), BLANCO, function()
        return FrameContainer:new{
            background = TARJETA, bordersize = 0, radius = px(28), padding = 0,
            CenterContainer:new{ dimen = Geom:new{ w = px(150), h = px(150) },
                texto(I.musica, 64, { color = Blitbuffer.COLOR_GRAY_3 }) },
        }
    end)
    local ancho_titulo = w - 2 * margen - px(150) - px(22)
    local datos = VerticalGroup:new{
        align = "left",
        texto("AHORA SUENA", 14, { negrita = true, color = TENUE }),
        VerticalSpan:new{ width = px(6) },
        texto(c and c.titulo or "Nada sonando", 26, { negrita = true, max = ancho_titulo }),
        VerticalSpan:new{ width = px(6) },
        texto(c and c.nombre or "Elige una canción en Menu → Lista de canciones", 15,
            { color = TENUE, max = ancho_titulo }),
        VerticalSpan:new{ width = px(10) },
        pildora(c and string.format("Canción %d de %d", indice, #lista) or (#lista .. " canciones")),
    }
    local cabecera = HorizontalGroup:new{
        align = "center",
        HorizontalSpan:new{ width = margen }, portada, HorizontalSpan:new{ width = px(22) }, datos,
    }
    return LeftContainer:new{ dimen = Geom:new{ w = w, h = cabecera:getSize().h }, cabecera }
end

--- Una fila de «A continuación» (n = 1…3), con el gris del foco si lo tiene.
function Reproductor:filaProxima(n)
    local p = self.proximas[n]
    local interior = Screen:getWidth() - 2 * px(24) - 2 * px(18)
    local enfocada = self.foco.zona == "lista" and self.foco.i == n
    local dur = Musica.duracion(p.cancion)
    return FrameContainer:new{
        background = enfocada and FOCO or nil, bordersize = 0, radius = px(12),
        padding = 0, padding_left = px(8), padding_right = px(8), padding_top = px(5), padding_bottom = px(5),
        extremos(texto(p.cancion.titulo, 17, { negrita = enfocada, max = interior - px(80) }),
            texto(dur > 0 and Mp3.tiempo(dur) or "", 16, { color = TENUE }), interior - px(16)),
    }
end

--- La tarjeta «A continuación»: las próximas 3, cada una en su marco (para mover el foco).
function Reproductor:caja()
    local w = Screen:getWidth()
    local c = Musica.actual()
    self.proximas = Musica.proximas(3)
    self.marcos_proximas = {}
    local tarjeta = VerticalGroup:new{ align = "left",
        texto("A CONTINUACIÓN", 14, { negrita = true, color = TENUE }), VerticalSpan:new{ width = px(4) } }
    if #self.proximas == 0 then
        tarjeta[#tarjeta + 1] = texto(c and "Es la última de la lista" or "—", 17, { color = TENUE })
    end
    for n in ipairs(self.proximas) do
        self.marcos_proximas[n] = marco(self:filaProxima(n))
        tarjeta[#tarjeta + 1] = self.marcos_proximas[n]
    end
    Musica.guardarDuraciones()
    return FrameContainer:new{
        background = TARJETA, bordersize = 0, radius = px(22), padding = px(14),
        padding_left = px(18), padding_right = px(18), width = w - 2 * px(24),
        tarjeta,
    }
end

--- Mueve el foco y repinta solo lo que cambia: la fila de botones o las filas de la tarjeta.
function Reproductor:moverFoco(nuevo)
    local viejo = self.foco
    self.foco = nuevo
    local ok = true
    for _, f in ipairs({ viejo, nuevo }) do
        if f.zona == "botones" then
            ok = self:repintarBotones({ f.i }) and ok
        elseif self.marcos_proximas and self.marcos_proximas[f.i] then
            ok = self:repintarParte(self.marcos_proximas[f.i], self:filaProxima(f.i), TARJETA) and ok
        end
    end
    if not ok then self:redibujar() end
end

--- Otra canción: título, progreso, botones y «A continuación», sin la barra, las píldoras ni el pie.
-- Si cambia cuántas próximas hay (y con ello el alto de la tarjeta), la pantalla entera.
function Reproductor:cambiarPista()
    self.foco = { zona = "botones", i = 3 }
    if #Musica.proximas(3) ~= #(self.proximas or {}) then return self:redibujar() end
    local ok = self:repintarParte(self.marco_cabecera, self:cabecera())
    ok = self:repintarParte(self.marco_progreso, self:grupoProgreso()) and ok
    ok = self:repintarBotones({ 1, 2, 3, 4, 5 }) and ok
    ok = self:repintarParte(self.marco_caja, self:caja()) and ok
    if not ok then self:redibujar() end
end

--- La fila de los cinco botones, centrada a lo ancho de la pantalla; cada botón en su marco.
function Reproductor:filaBotones()
    local e = Musica.estado()
    local fila = HorizontalGroup:new{ align = "center" }
    self.marcos_botones = {}
    for n, id in ipairs(BOTONES) do
        if n > 1 then fila[#fila + 1] = HorizontalSpan:new{ width = px(14) } end
        self.marcos_botones[n] = marco(self:boton(id, self.foco.zona == "botones" and self.foco.i == n, e))
        fila[#fila + 1] = self.marcos_botones[n]
    end
    return centrado(fila, Screen:getWidth())
end

--- Repinta solo los botones n de la lista (el que pierde el foco y el que lo gana, o el ▶ / ‖).
-- Los botones son iconos SVG ya aplanados (plano): pintarlos es copiar sus bytes, así que basta con
-- repintar cada uno en su marco (como el plugin K3 Audio Player; la caché de bytes de la 1.19 sobra).
function Reproductor:repintarBotones(lista)
    local e = Musica.estado()
    for _, n in ipairs(lista) do
        local m = self.marcos_botones and self.marcos_botones[n]
        if not (m and m.dimen and m.dimen.x) then
            return self:repintarParte(self.marco_botones, self:filaBotones())
        end
        local enfocado = self.foco.zona == "botones" and self.foco.i == n
        if not self:repintarParte(m, self:boton(BOTONES[n], enfocado, e)) then return false end
    end
    return true
end

--- La píldora del volumen, siempre del ancho de «Volumen 150 %» (no mueve las de al lado).
function Reproductor:pildoraVolumen()
    local p = pildora("Volumen " .. Musica.volumen() .. " %")
    local ancho = pildora("Volumen 150 %"):getSize().w
    return CenterContainer:new{ dimen = Geom:new{ w = ancho, h = p:getSize().h }, p }
end

function Reproductor:grupoProgreso()
    local w = Screen:getWidth()
    local ancho = w - 2 * px(32)
    local e = Musica.estado()
    local c = Musica.actual()
    local dur = (e.dur and e.dur > 0) and e.dur or (c and Musica.duracion(c)) or 0
    local pos = math.min(e.pos or 0, dur > 0 and dur or math.huge)
    self.pos_mostrada = pos
    local barra = ProgressWidget:new{
        width = ancho, height = px(12), percentage = dur > 0 and pos / dur or 0,
        radius = px(6), bordersize = 0, margin_h = 0, margin_v = 0,
        bgcolor = PILDORA, fillcolor = NEGRO,
    }
    local tiempos = extremos(texto(Mp3.tiempo(pos), 17, { negrita = true }),
        texto(dur > 0 and Mp3.tiempo(dur) or "--:--", 17, { color = TENUE }), ancho)
    return CenterContainer:new{ dimen = Geom:new{ w = w, h = px(56) },
        VerticalGroup:new{ align = "center", barra, VerticalSpan:new{ width = px(8) }, tiempos } }
end

--- Un botón: círculo (anterior, siguiente), píldora (−15, +15) o el círculo negro de reproducir,
-- con un anillo gris cuando tiene el foco.
function Reproductor:boton(id, enfocado, e)
    local foco = enfocado and "_foco" or ""
    if id == "play" then
        local tam = px(100)
        local lado = tam + 2 * px(4) + 2 * px(5)
        local pausa = e.estado == "reproduciendo"
        return icono((pausa and "rep_pausa" or "rep_play") .. foco, lado, lado, BLANCO, function()
            local circulo = FrameContainer:new{
                background = NEGRO, bordersize = 0, radius = tam / 2, padding = 0,
                CenterContainer:new{ dimen = Geom:new{ w = tam, h = tam },
                    texto(pausa and I.pausa or I.play, 38, { color = BLANCO }) },
            }
            return FrameContainer:new{
                bordersize = px(5), color = enfocado and FOCO or BLANCO, background = BLANCO,
                radius = tam / 2 + px(9), padding = px(4), circulo,
            }
        end)
    end
    local ancho, alto, contenido
    local pildora_boton = id == "menos" or id == "mas"
    if pildora_boton then
        ancho, alto = px(76), px(52)
        contenido = texto(id == "menos" and "−15" or "+15", 19, { negrita = true })
    else
        ancho, alto = px(66), px(66)
        contenido = texto(id == "anterior" and I.anterior or I.siguiente, 24)
    end
    local dibujado = function()
        return FrameContainer:new{
            background = enfocado and FOCO or BLANCO, bordersize = px(2), color = NEGRO,
            radius = alto / 2, padding = 0,
            CenterContainer:new{ dimen = Geom:new{ w = ancho, h = alto }, contenido },
        }
    end
    local W, H = ancho + 2 * px(2), alto + 2 * px(2)
    if not pildora_boton then return icono("rep_" .. id .. foco, W, H, BLANCO, dibujado) end
    -- −15 / +15: la píldora es SVG y el texto va encima
    local fondo = icono("rep_pildora" .. foco, W, H, BLANCO, function() return nil end)
    if not fondo then return dibujado() end
    local dimen = Geom:new{ w = W, h = H }
    return OverlapGroup:new{ dimen = dimen, fondo, CenterContainer:new{ dimen = dimen, contenido } }
end

function Reproductor:alCambiar(cambio)
    if cambio == "pos" then
        local e = Musica.estado()
        local pos = e.pos or 0
        -- cada 30 s, o enseguida tras un salto (cada redibujo cuesta CPU que la música también usa)
        if math.floor(pos / 30) == math.floor((self.pos_mostrada or 0) / 30)
            and math.abs(pos - (self.pos_mostrada or 0)) < 32 then return end
        self:repintarParte(self.marco_progreso, self:grupoProgreso())
        return
    end
    if cambio == "volumen" then
        self:repintarParte(self.marco_volumen, self:pildoraVolumen())
        return
    end
    if cambio == "estado" then
        local estado = Musica.estado().estado
        if estado == "reproduciendo" or estado == "pausa" then
            -- solo cambia el botón ▶ / ‖ (la ♪ de la barra la cambia actualizarEstado)
            self:repintarBotones({ 3 })
            return
        end
    end
    if cambio == "pista" then return self:cambiarPista() end
    self:redibujar()
end

function Reproductor:accionar(id)
    if id == "anterior" then Musica.anterior()
    elseif id == "menos" then Musica.mover(-15)
    elseif id == "play" then Musica.alternar()
    elseif id == "mas" then Musica.mover(15)
    elseif id == "siguiente" then Musica.siguiente(true)
    end
end

function Reproductor:onIzquierda()
    if self.foco.zona == "botones" and self.foco.i > 1 then
        self.foco.i = self.foco.i - 1
        if not self:repintarBotones({ self.foco.i + 1, self.foco.i }) then self:redibujar() end
    end
    return true
end

function Reproductor:onDerecha()
    if self.foco.zona == "botones" and self.foco.i < #BOTONES then
        self.foco.i = self.foco.i + 1
        if not self:repintarBotones({ self.foco.i - 1, self.foco.i }) then self:redibujar() end
    end
    return true
end

function Reproductor:onAbajo()
    if self.foco.zona == "botones" then
        if #(self.proximas or {}) > 0 then self:moverFoco{ zona = "lista", i = 1 } end
    elseif self.foco.i < #self.proximas then
        self:moverFoco{ zona = "lista", i = self.foco.i + 1 }
    end
    return true
end

function Reproductor:onArriba()
    if self.foco.zona ~= "lista" then return true end
    if self.foco.i > 1 then
        self:moverFoco{ zona = "lista", i = self.foco.i - 1 }
    else
        self:moverFoco{ zona = "botones", i = 3 }
    end
    return true
end

function Reproductor:onActivar()
    if self.foco.zona == "lista" then
        local p = self.proximas and self.proximas[self.foco.i]
        if p then Musica.reproducir(p.indice, 0) end
    else
        self:accionar(BOTONES[self.foco.i])
    end
    return true
end

function Reproductor:onPaginaSiguiente() Musica.siguiente(true) return true end
function Reproductor:onPaginaAnterior() Musica.anterior() return true end

function Reproductor:onMenu()
    M.menu(self)
    return true
end

---------------------------------------------------------------- lista de canciones

local Canciones = Pantalla:extend{
    name = "bsh_k3_canciones",
    titulo = "Canciones",
    pagina = 1,
    desde_reproductor = false, -- si se abrió desde el reproductor, al elegir se vuelve a él
}

local function textoTotal()
    local n = #Musica.canciones()
    local t, todas = Musica.total()
    local s = n .. (n == 1 and " canción" or " canciones")
    if todas and t > 0 then
        local h, m = math.floor(t / 3600), math.floor(t / 60) % 60
        s = s .. " · " .. (h > 0 and (h .. " h " .. m .. " min") or (m .. " min"))
    end
    return s
end

--- Una fila: número (o ♪ si suena), título y duración. La que suena va en negro.
function Canciones:fila(i, c, enfocada, ancho)
    local suena = (select(2, Musica.actual())) == i and Musica.activa()
    local color = suena and BLANCO or NEGRO
    local dur = Musica.duracion(c)
    local izq = HorizontalGroup:new{ align = "center",
        CenterContainer:new{ dimen = Geom:new{ w = px(30), h = px(24) },
            texto(suena and I.musica or tostring(i), 15, { negrita = enfocada or suena, color = suena and BLANCO or TENUE }) },
        HorizontalSpan:new{ width = px(12) },
        texto(c.titulo, 18, { negrita = enfocada or suena, color = color, max = ancho - px(130) }),
    }
    local der = texto(dur > 0 and Mp3.tiempo(dur) or "", 15, { color = suena and BLANCO or TENUE })
    local fondo = nil
    if suena then fondo = enfocada and Blitbuffer.COLOR_GRAY_4 or NEGRO
    elseif enfocada then fondo = FOCO end
    return FrameContainer:new{
        background = fondo, bordersize = 0, radius = px(18), padding = 0,
        padding_left = px(14), padding_right = px(14), padding_top = px(10), padding_bottom = px(10),
        extremos(izq, der, ancho - px(28)),
    }
end

function Canciones:construir()
    local w, h = Screen:getWidth(), Screen:getHeight()
    local lista = Musica.canciones()
    if not self.foco then
        local _, i = Musica.actual()
        self.foco = i and { zona = "filas", i = i } or (#lista > 0 and { zona = "filas", i = 1 } or { zona = "botones", i = 1 })
    end
    local ancho = w - 2 * px(16)

    -- cuántas filas caben: lo que deja la barra, la cabecera y el pie
    local alto_fila = px(50)
    if lista[1] then alto_fila = self:fila(1, lista[1], false, ancho):getSize().h + px(4) end
    local barra_h = self.alto_barra or px(60)
    local libre = h - barra_h - px(84) - px(50) - px(16)
    self.por_pagina = math.max(1, math.floor(libre / alto_fila))
    self.paginas = math.max(1, math.ceil(#lista / self.por_pagina))
    if self.foco.zona == "filas" then
        self.pagina = math.floor((self.foco.i - 1) / self.por_pagina) + 1
    end
    self.pagina = math.max(1, math.min(self.pagina, self.paginas))

    -- cabecera: carpeta, total y los botones «Todo» y «Aleatorio»
    self.marco_cab_botones = marco(self:botonesCabecera())
    local info = VerticalGroup:new{ align = "left",
        texto("music/", 22, { negrita = true }),
        texto(textoTotal(), 15, { color = TENUE }) }
    local cabecera = FrameContainer:new{ bordersize = 0, padding = 0,
        padding_left = px(24), padding_right = px(24), padding_top = px(16), padding_bottom = px(12),
        extremos(info, self.marco_cab_botones, w - 2 * px(24)) }

    -- cada fila en su marco: al mover el foco dentro de la página se repintan solo dos filas
    self.marcos_filas = {}
    local filas = VerticalGroup:new{ align = "center" }
    if #lista == 0 then
        filas[#filas + 1] = texto("No hay canciones en la carpeta music/ del Kindle.", 17, { color = TENUE })
    end
    local primera = (self.pagina - 1) * self.por_pagina + 1
    for i = primera, math.min(#lista, primera + self.por_pagina - 1) do
        self.marcos_filas[i] = marco(self:fila(i, lista[i], self.foco.zona == "filas" and self.foco.i == i, ancho))
        filas[#filas + 1] = self.marcos_filas[i]
        filas[#filas + 1] = VerticalSpan:new{ width = px(4) }
    end
    Musica.guardarDuraciones()
    self:armarCanciones(cabecera, filas)
end

--- «Todo» y «Aleatorio», con el foco si lo tienen.
function Canciones:botonesCabecera()
    local foco_b = self.foco.zona == "botones" and self.foco.i
    local todo = FrameContainer:new{
        background = foco_b == 1 and Blitbuffer.COLOR_GRAY_4 or NEGRO, bordersize = 0, radius = px(20),
        padding = 0, padding_left = px(16), padding_right = px(16), padding_top = px(8), padding_bottom = px(8),
        texto(I.play .. "  Todo", 16, { negrita = true, color = BLANCO }),
    }
    local aleatorio = FrameContainer:new{
        background = foco_b == 2 and FOCO or BLANCO, bordersize = px(2), color = NEGRO, radius = px(20),
        padding = 0, padding_left = px(14), padding_right = px(14), padding_top = px(6), padding_bottom = px(6),
        texto(I.aleatorio .. "  Aleatorio", 16, { negrita = true }),
    }
    return HorizontalGroup:new{ align = "center", todo, HorizontalSpan:new{ width = px(10) }, aleatorio }
end

function Canciones:armarCanciones(cabecera, filas)
    local w = Screen:getWidth()
    local contenido = VerticalGroup:new{ align = "center", cabecera, filas }
    local pie = FrameContainer:new{ bordersize = 0, padding = 0,
        padding_left = px(20), padding_right = px(20), padding_bottom = px(12), padding_top = px(8),
        OverlapGroup:new{
            dimen = Geom:new{ w = w - px(40), h = px(30) },
            LeftContainer:new{ dimen = Geom:new{ w = w - px(40), h = px(30) },
                texto("▲ ▼ elegir · Press reproducir", 13, { color = TENUE }) },
            CenterContainer:new{ dimen = Geom:new{ w = w - px(40), h = px(30) },
                pildora(string.format("Pág. %d de %d", self.pagina, self.paginas), { tam = 13 }) },
            RightContainer:new{ dimen = Geom:new{ w = w - px(40), h = px(30) },
                texto("Back volver", 13, { color = TENUE }) },
        } }
    self:armar(contenido, pie)
end

--- Otra canción o play / pausa: cambia la fila que suena (♪ y fondo negro); se repintan solo las
-- filas de la página.
function Canciones:alCambiar(cambio)
    if cambio ~= "pista" and cambio ~= "estado" then return end
    local lista = Musica.canciones()
    local ancho = Screen:getWidth() - 2 * px(16)
    local ok = next(self.marcos_filas or {}) ~= nil
    for i, m in pairs(self.marcos_filas or {}) do
        if lista[i] then
            local enfocada = self.foco.zona == "filas" and self.foco.i == i
            ok = self:repintarParte(m, self:fila(i, lista[i], enfocada, ancho)) and ok
        end
    end
    if not ok then self:redibujar() end
end

--- Mueve el foco. Dentro de la misma página repinta solo lo que cambia (dos filas, o una fila y los
-- botones de arriba); si la fila nueva está en otra página, la pantalla entera.
function Canciones:moverFoco(nuevo)
    local viejo = self.foco
    self.foco = nuevo
    local marcos = self.marcos_filas or {}
    if nuevo.zona == "filas" and not marcos[nuevo.i] then return self:redibujar() end
    local lista = Musica.canciones()
    local ancho = Screen:getWidth() - 2 * px(16)
    local ok = true
    for k, f in ipairs({ viejo, nuevo }) do
        if f.zona == "botones" then
            if k == 1 or viejo.zona ~= "botones" then
                ok = self:repintarParte(self.marco_cab_botones, self:botonesCabecera()) and ok
            end
        elseif marcos[f.i] and lista[f.i] then
            local enfocada = nuevo.zona == "filas" and nuevo.i == f.i
            ok = self:repintarParte(marcos[f.i], self:fila(f.i, lista[f.i], enfocada, ancho)) and ok
        end
    end
    if not ok then self:redibujar() end
end

function Canciones:onAbajo()
    local n = #Musica.canciones()
    if self.foco.zona == "botones" then
        if n == 0 then return true end
        self:moverFoco{ zona = "filas", i = (self.pagina - 1) * self.por_pagina + 1 }
    elseif self.foco.i < n then
        self:moverFoco{ zona = "filas", i = self.foco.i + 1 }
    end
    return true
end

function Canciones:onArriba()
    if self.foco.zona == "botones" then return true end
    if self.foco.i > 1 then
        self:moverFoco{ zona = "filas", i = self.foco.i - 1 }
    else
        self:moverFoco{ zona = "botones", i = 1 }
    end
    return true
end

function Canciones:onIzquierda()
    if self.foco.zona == "botones" and self.foco.i == 2 then
        self:moverFoco{ zona = "botones", i = 1 }
    end
    return true
end

function Canciones:onDerecha()
    if self.foco.zona == "botones" and self.foco.i == 1 then
        self:moverFoco{ zona = "botones", i = 2 }
    end
    return true
end

function Canciones:pasarPagina(delta)
    local p = math.max(1, math.min(self.paginas, self.pagina + delta))
    if p == self.pagina then return end
    self.pagina = p
    self.foco = { zona = "filas", i = (p - 1) * self.por_pagina + 1 }
    self:redibujar()
end

function Canciones:onPaginaSiguiente() self:pasarPagina(1) return true end
function Canciones:onPaginaAnterior() self:pasarPagina(-1) return true end

--- Tras elegir: al reproductor (si se vino de él, se vuelve a él).
function Canciones:irAlReproductor()
    UIManager:close(self)
    if not self.desde_reproductor then
        UIManager:show(Reproductor:new{ app = self.app })
    end
end

function Canciones:onActivar()
    if self.foco.zona == "botones" then
        if #Musica.canciones() == 0 then return true end
        Musica.todo(self.foco.i == 2)
    else
        Musica.reproducir(self.foco.i, 0)
    end
    self:irAlReproductor()
    return true
end

function Canciones:onMenu() return true end

---------------------------------------------------------------- radio por internet

--- Radio por internet: la emisora puesta (icono, nombre, estado), sus tres botones (emisora anterior,
-- reproducir / detener, emisora siguiente) y la lista de emisoras sugeridas. ◀ ▶ mueven el foco entre
-- los botones, ▼ baja a la lista, Press acciona, las teclas de página cambian de emisora, Menu abre
-- las opciones y Back vuelve (la radio sigue sonando).
local Radio = Pantalla:extend{
    name = "bsh_k3_radio",
    titulo = "Radio por internet",
}

local BOTONES_RADIO = { "anterior", "play", "siguiente" }

local TEXTO_ESTADO = {
    conectando = "Conectando…", reproduciendo = "EN VIVO", pausa = "Detenida",
    error = "Sin conexión", detenido = "Detenida",
}

local AVISO_CORTES = "Aviso: el formato de este stream puede provocar cortes breves en algunos momentos "
    .. "(el decodificador del K3 se reinicia)."

function Radio:construir()
    local _e, i = Musica.emisora()
    self.foco = self.foco or { zona = "botones", i = 2 }
    local w = Screen:getWidth()
    self.marco_cabecera = marco(self:cabecera())
    self.marco_estado = FrameContainer:new{ bordersize = 0, padding = 0, width = w, height = px(40),
        self:lineaEstado() }
    local fila = self:filaBotones()
    self.marco_botones = FrameContainer:new{ bordersize = 0, padding = 0, width = w, height = fila:getSize().h, fila }
    self.marco_lista = marco(self:listaEmisoras())
    local contenido = VerticalGroup:new{
        align = "center",
        VerticalSpan:new{ width = px(16) },
        self.marco_cabecera,
        VerticalSpan:new{ width = px(8) },
        self.marco_estado,
        VerticalSpan:new{ width = px(6) },
        self.marco_botones,
        VerticalSpan:new{ width = px(14) },
        self.marco_lista,
    }
    self.emisora_mostrada = i
    local pie = FrameContainer:new{ bordersize = 0, padding = px(10),
        centrado(texto("◀ ▶ elegir · Press accionar · Menu opciones · Back: la radio sigue", 13,
            { color = TENUE }), w - px(20)) }
    self:armar(contenido, pie)
end

--- Icono de radio, nombre de la emisora y qué es; con BBN, el aviso de cortes.
function Radio:cabecera()
    local w = Screen:getWidth()
    local margen = px(32)
    local em = Musica.emisora() or Musica.EMISORAS[Musica.ultimaEmisora()]
    local lado = px(120)
    local portada = icono("rep_radio", lado, lado, BLANCO, function()
        return FrameContainer:new{
            background = TARJETA, bordersize = 0, radius = px(24), padding = 0,
            CenterContainer:new{ dimen = Geom:new{ w = lado, h = lado },
                texto("\u{F1EB}", 56, { color = Blitbuffer.COLOR_GRAY_3 }) },
        }
    end)
    local ancho = w - 2 * margen - lado - px(22)
    local datos = VerticalGroup:new{
        align = "left",
        texto(Musica.emisora() and "AL AIRE" or "RADIO POR INTERNET", 14, { negrita = true, color = TENUE }),
        VerticalSpan:new{ width = px(6) },
        texto(em.nombre, 24, { negrita = true, max = ancho }),
        VerticalSpan:new{ width = px(6) },
        texto(em.info, 15, { color = TENUE, max = ancho }),
        VerticalSpan:new{ width = px(6) },
        -- siempre el mismo alto (dos líneas), con aviso o sin él: la cabecera no cambia de tamaño
        TextBoxWidget:new{ text = em.cortes and AVISO_CORTES or " \n ", face = Font:getFace("cfont", 13),
            fgcolor = NEGRO, bold = true, width = ancho },
    }
    local cabecera = HorizontalGroup:new{ align = "center",
        HorizontalSpan:new{ width = margen }, portada, HorizontalSpan:new{ width = px(22) }, datos }
    return LeftContainer:new{ dimen = Geom:new{ w = w, h = cabecera:getSize().h }, cabecera }
end

--- «EN VIVO · 12:30 escuchado», «Conectando…», «Detenida»… y el volumen.
function Radio:lineaEstado()
    local w = Screen:getWidth()
    local e = Musica.estado()
    local puesta = Musica.emisora() ~= nil
    local estado = puesta and (e.estado or "detenido") or "detenido"
    self.pos_mostrada = e.pos or 0
    local izq = pildora(TEXTO_ESTADO[estado] or estado,
        (estado == "reproduciendo") and { fondo = NEGRO, color = BLANCO } or nil)
    local escuchado = (puesta and estado == "reproduciendo") and (Mp3.tiempo(e.pos or 0) .. " escuchado") or ""
    local fila = HorizontalGroup:new{ align = "center", izq, HorizontalSpan:new{ width = px(12) },
        texto(escuchado, 16, { color = TENUE }) }
    return CenterContainer:new{ dimen = Geom:new{ w = w, h = px(40) },
        extremos(fila, texto("Volumen " .. Musica.volumen() .. " %", 16, { color = TENUE }), w - 2 * px(32)) }
end

local function estadoBoton()
    return { estado = Musica.sonando() and "reproduciendo" or "pausa" }
end

function Radio:filaBotones()
    local e = estadoBoton()
    local fila = HorizontalGroup:new{ align = "center" }
    self.marcos_botones = {}
    for n, id in ipairs(BOTONES_RADIO) do
        if n > 1 then fila[#fila + 1] = HorizontalSpan:new{ width = px(24) } end
        self.marcos_botones[n] = marco(Reproductor.boton(self, id, self.foco.zona == "botones" and self.foco.i == n, e))
        fila[#fila + 1] = self.marcos_botones[n]
    end
    return centrado(fila, Screen:getWidth())
end

function Radio:repintarBotones(lista)
    local e = estadoBoton()
    for _, n in ipairs(lista) do
        local m = self.marcos_botones and self.marcos_botones[n]
        if not (m and m.dimen and m.dimen.x) then
            return self:repintarParte(self.marco_botones, self:filaBotones())
        end
        local enfocado = self.foco.zona == "botones" and self.foco.i == n
        if not self:repintarParte(m, Reproductor.boton(self, BOTONES_RADIO[n], enfocado, e)) then return false end
    end
    return true
end

--- Una fila de emisora: ♪ y fondo negro en la que suena, gris si tiene el foco; «puede cortarse» en BBN.
function Radio:filaEmisora(n)
    local em = Musica.EMISORAS[n]
    local ancho = Screen:getWidth() - 2 * px(24) - 2 * px(14)
    local _e, puesta = Musica.emisora()
    local suena = puesta == n
    local enfocada = self.foco.zona == "lista" and self.foco.i == n
    local fondo = nil
    if suena then fondo = enfocada and Blitbuffer.COLOR_GRAY_4 or NEGRO
    elseif enfocada then fondo = FOCO end
    local color = suena and BLANCO or NEGRO
    return FrameContainer:new{
        background = fondo, bordersize = 0, radius = px(14), padding = 0,
        padding_left = px(10), padding_right = px(10), padding_top = px(6), padding_bottom = px(6),
        extremos(HorizontalGroup:new{ align = "center",
                CenterContainer:new{ dimen = Geom:new{ w = px(24), h = px(22) },
                    texto(suena and I.musica or tostring(n), 14, { negrita = true, color = suena and BLANCO or TENUE }) },
                HorizontalSpan:new{ width = px(10) },
                texto(em.nombre, 17, { negrita = enfocada or suena, color = color, max = ancho - px(160) }) },
            texto(em.cortes and "puede cortarse" or "", 13, { color = suena and BLANCO or TENUE }), ancho - px(20)),
    }
end

function Radio:listaEmisoras()
    local w = Screen:getWidth()
    self.marcos_emisoras = {}
    local tarjeta = VerticalGroup:new{ align = "left",
        texto("EMISORAS SUGERIDAS", 14, { negrita = true, color = TENUE }), VerticalSpan:new{ width = px(4) } }
    for n in ipairs(Musica.EMISORAS) do
        self.marcos_emisoras[n] = marco(self:filaEmisora(n))
        tarjeta[#tarjeta + 1] = self.marcos_emisoras[n]
    end
    return FrameContainer:new{
        background = TARJETA, bordersize = 0, radius = px(22), padding = px(12),
        padding_left = px(14), padding_right = px(14), width = w - 2 * px(24),
        tarjeta,
    }
end

function Radio:moverFoco(nuevo)
    local viejo = self.foco
    self.foco = nuevo
    local ok = true
    for _, f in ipairs({ viejo, nuevo }) do
        if f.zona == "botones" then
            ok = self:repintarBotones({ f.i }) and ok
        elseif self.marcos_emisoras and self.marcos_emisoras[f.i] then
            ok = self:repintarParte(self.marcos_emisoras[f.i], self:filaEmisora(f.i), TARJETA) and ok
        end
    end
    if not ok then self:redibujar() end
end

function Radio:alCambiar(cambio)
    if cambio == "pos" then
        local pos = Musica.estado().pos or 0
        -- cada 30 s (cada repintado cuesta CPU que el audio también usa)
        if math.floor(pos / 30) == math.floor((self.pos_mostrada or 0) / 30) then return end
        self:repintarParte(self.marco_estado, self:lineaEstado())
        return
    end
    if cambio == "estado" or cambio == "volumen" then
        self:repintarParte(self.marco_estado, self:lineaEstado())
        if cambio == "estado" then self:repintarBotones({ 2 }) end
        return
    end
    if cambio == "pista" then
        -- otra emisora: cabecera, estado, ▶ / ‖ y las dos filas que cambian
        local _e, i = Musica.emisora()
        local ok = self:repintarParte(self.marco_cabecera, self:cabecera())
        ok = self:repintarParte(self.marco_estado, self:lineaEstado()) and ok
        ok = self:repintarBotones({ 2 }) and ok
        for _, n in ipairs({ self.emisora_mostrada, i }) do
            if n and self.marcos_emisoras and self.marcos_emisoras[n] then
                ok = self:repintarParte(self.marcos_emisoras[n], self:filaEmisora(n), TARJETA) and ok
            end
        end
        self.emisora_mostrada = i
        if not ok then self:redibujar() end
        return
    end
    self:redibujar()
end

function Radio:accionar(id)
    local total = #Musica.EMISORAS
    local ultima = Musica.ultimaEmisora()
    if id == "play" then
        if Musica.emisora() then Musica.alternar() else Musica.reproducirEmisora(ultima) end
    elseif id == "siguiente" then
        if Musica.emisora() then Musica.siguiente(true) else Musica.reproducirEmisora(ultima % total + 1) end
    elseif id == "anterior" then
        if Musica.emisora() then Musica.anterior() else Musica.reproducirEmisora((ultima - 2) % total + 1) end
    end
end

function Radio:onIzquierda()
    if self.foco.zona == "botones" and self.foco.i > 1 then
        self.foco.i = self.foco.i - 1
        if not self:repintarBotones({ self.foco.i + 1, self.foco.i }) then self:redibujar() end
    end
    return true
end

function Radio:onDerecha()
    if self.foco.zona == "botones" and self.foco.i < #BOTONES_RADIO then
        self.foco.i = self.foco.i + 1
        if not self:repintarBotones({ self.foco.i - 1, self.foco.i }) then self:redibujar() end
    end
    return true
end

function Radio:onAbajo()
    if self.foco.zona == "botones" then
        local _e, i = Musica.emisora()
        self:moverFoco{ zona = "lista", i = i or 1 }
    elseif self.foco.i < #Musica.EMISORAS then
        self:moverFoco{ zona = "lista", i = self.foco.i + 1 }
    end
    return true
end

function Radio:onArriba()
    if self.foco.zona ~= "lista" then return true end
    if self.foco.i > 1 then
        self:moverFoco{ zona = "lista", i = self.foco.i - 1 }
    else
        self:moverFoco{ zona = "botones", i = 2 }
    end
    return true
end

function Radio:onActivar()
    if self.foco.zona == "lista" then
        local _e, i = Musica.emisora()
        if i == self.foco.i then Musica.alternar() else Musica.reproducirEmisora(self.foco.i) end
    else
        self:accionar(BOTONES_RADIO[self.foco.i])
    end
    return true
end

function Radio:onPaginaSiguiente() self:accionar("siguiente") return true end
function Radio:onPaginaAnterior() self:accionar("anterior") return true end

function Radio:onMenu()
    M.menuRadio(self)
    return true
end

---------------------------------------------------------------- menú del reproductor

M.Reproductor = Reproductor
M.Canciones = Canciones
M.Radio = Radio

local TECLAS = [[
En cualquier pantalla de BSH
  Alt + Espacio   reproducir / pausa
  Alt + F         canción siguiente
  Alt + M         abrir el reproductor
  Volumen + / −   subir / bajar el volumen

En el reproductor
  ◀ ▶             mover el foco entre los botones
  ▲ ▼             bajar a «A continuación» y volver
  Press           accionar
  Teclas de página   canción siguiente / anterior
  Menu            opciones
  Back            volver; la música sigue

En la lista de canciones
  ▲ ▼  elegir · Press  reproducir · páginas  pasar de página

En la radio por internet
  ◀ ▶  botones · ▲ ▼  emisoras · Press  sintonizar / detener
  Teclas de página   emisora siguiente / anterior
  Alt + Espacio / Alt + F también detienen / cambian de emisora]]

function M.menu(rep)
    local opciones = {}
    local function opcion(icono, t, accion) opciones[#opciones + 1] = { icono .. "   " .. t, accion } end
    local falta = Musica.faltaApagar()
    opcion(I.reloj, "Apagar en… · " .. (falta and (falta .. " min") or "no"), function()
        local o = {}
        for _, m in ipairs({ 15, 30, 45, 60, 90 }) do
            o[#o + 1] = { texto = m .. " minutos", al_tocar = function() Musica.apagarEn(m) end }
        end
        o[#o + 1] = { texto = "No apagar", actual = not falta, al_tocar = function() Musica.apagarEn(nil) end }
        elegir("Apagar la música en…", o)
    end)
    opcion(I.volumen, "Volumen · " .. Musica.volumen() .. " %", function()
        local o = {}
        for _, v in ipairs({ 20, 40, 60, 70, 80, 100, 120, 150 }) do
            o[#o + 1] = { texto = v .. " %", actual = Musica.volumen() == v, al_tocar = function() Musica.volumen(v) end }
        end
        elegir("Volumen", o)
    end)
    opcion(I.repetir, "Repetir · " .. TEXTO_REPETIR[Musica.repetir()], function()
        local o = {}
        for _, m in ipairs(Musica.REPETIR) do
            o[#o + 1] = { texto = "Repetir: " .. TEXTO_REPETIR[m], actual = Musica.repetir() == m,
                al_tocar = function() Musica.repetir(m) end }
        end
        elegir("Repetir", o)
    end)
    opcion(I.aleatorio, "Aleatorio · " .. (Musica.aleatorio() and "sí" or "no"), function()
        Musica.aleatorio(not Musica.aleatorio())
    end)
    opcion(I.ir, "Ir al minuto…", function()
        local dialogo
        dialogo = InputDialog:new{
            title = "Ir al minuto",
            description = "Escribe minutos:segundos (por ejemplo 1:30) o solo los minutos.",
            input = "", input_hint = "1:30",
            buttons = { {
                { text = "Cancelar", id = "close", callback = function() UIManager:close(dialogo) end },
                { text = "Ir", is_enter_default = true, callback = function()
                    local t = dialogo:getInputText()
                    UIManager:close(dialogo)
                    local m, s = t:match("^%s*(%d+)%s*[:%.]%s*(%d+)%s*$")
                    local seg = m and (tonumber(m) * 60 + tonumber(s))
                        or (t:match("^%s*(%d+)%s*$") and tonumber(t) * 60)
                    if seg then Musica.ir(seg) end
                end },
            } },
        }
        UIManager:show(dialogo)
        dialogo:onShowKeyboard()
    end)
    opcion(I.lista, "Lista de canciones", function()
        UIManager:show(Canciones:new{ app = rep.app, desde_reproductor = true })
    end)
    opcion("\u{F1EB}", "Radio por internet", function()
        UIManager:close(rep)
        M.abrirRadio(rep.app)
    end)
    opcion(I.detener, "Detener la música", function()
        Musica.detener()
        UIManager:close(rep)
    end)
    opcion(I.teclas, "Teclas del reproductor", function()
        UIManager:show(InfoMessage:new{ text = TECLAS, monospace_font = true })
    end)
    opcion("\u{F05A}", "Acerca de", function() M.acerca(rep) end)
    local Panel = require("bsh_k3_panel")
    UIManager:show(Panel:new{ titulo = "Opciones de la música", opciones = opciones, arriba = rep.alto_barra },
        nil, nil, 0, rep.alto_barra)
end

--- «Acerca de» del reproductor (K3 Audio Player): su logo, autor, GitHub y datos de la música.
function M.acerca(rep)
    local ok_v, version = pcall(function() return require("bsh_actualizar").version() end)
    local ok_l, lfs = pcall(require, "libs/libkoreader-lfs")
    local base = ok_l and lfs.currentdir() or "."
    UIManager:show(require("bsh_acerca"):new{
        plugin_path = (rep and rep.app and rep.app.path) or DIR_APP,
        logo = DIR_ICONOS .. "rep_app.svg",
        nombre = "K3 Audio Player",
        version = "Versión 1.0 · en Bible Study Hub for K3 " .. (ok_v and version or ""),
        descripcion = "Reproductor de música para Kindle 3.\nElaborado por lmart89.",
        github = "github.com/Lmart89",
        sin_cerrar = true,
        datos = {
            { "Carpeta de música", Musica.CARPETA },
            { "Canciones", tostring(#Musica.canciones()) },
            { "Registro del motor", base .. "/musica.log" },
        },
    })
end

--- Opciones de la radio: apagado programado, volumen, volver a la música local, detener, teclas y
-- «Acerca de».
function M.menuRadio(radio)
    local opciones = {}
    local function opcion(icono_, t, accion) opciones[#opciones + 1] = { icono_ .. "   " .. t, accion } end
    local falta = Musica.faltaApagar()
    opcion(I.reloj, "Apagar en… · " .. (falta and (falta .. " min") or "no"), function()
        local o = {}
        for _, m in ipairs({ 15, 30, 45, 60, 90 }) do
            o[#o + 1] = { texto = m .. " minutos", al_tocar = function() Musica.apagarEn(m) end }
        end
        o[#o + 1] = { texto = "No apagar", actual = not falta, al_tocar = function() Musica.apagarEn(nil) end }
        elegir("Apagar la radio en…", o)
    end)
    opcion(I.volumen, "Volumen · " .. Musica.volumen() .. " %", function()
        local o = {}
        for _, v in ipairs({ 20, 40, 60, 70, 80, 100, 120, 150 }) do
            o[#o + 1] = { texto = v .. " %", actual = Musica.volumen() == v, al_tocar = function() Musica.volumen(v) end }
        end
        elegir("Volumen", o)
    end)
    opcion(I.lista, "Música local", function()
        UIManager:close(radio)
        M.abrir(radio.app, { musica_local = true })
    end)
    opcion(I.detener, "Detener la radio", function()
        Musica.detener()
        UIManager:close(radio)
    end)
    opcion(I.teclas, "Teclas del reproductor", function()
        UIManager:show(InfoMessage:new{ text = TECLAS, monospace_font = true })
    end)
    opcion("\u{F05A}", "Acerca de", function() M.acerca(radio) end)
    local Panel = require("bsh_k3_panel")
    UIManager:show(Panel:new{ titulo = "Opciones de la radio", opciones = opciones, arriba = radio.alto_barra },
        nil, nil, 0, radio.alto_barra)
end

--- Abre la radio por internet (no sintoniza nada sola: se elige una emisora). Desde el panel lateral
-- y desde el reproductor.
function M.abrirRadio(app)
    local top = UIManager:getNthTopWidget()
    if top and top.name == "bsh_k3_radio" then return end
    UIManager:show(Radio:new{ app = app })
end

--- Abre la música: la radio si hay una emisora puesta; el reproductor si suena algo; si no, la lista.
-- Sin canciones, un aviso. o.musica_local: a la música local aunque suene la radio.
function M.abrir(app, o)
    o = o or {}
    local top = UIManager:getNthTopWidget()
    if top and (top.name == "bsh_k3_reproductor" or top.name == "bsh_k3_canciones") then return end
    if Musica.emisora() and not o.musica_local then return M.abrirRadio(app) end
    local lista = Musica.canciones(true)
    if #lista == 0 then
        UIManager:show(InfoMessage:new{
            text = "No hay canciones en la carpeta music/ del Kindle.\n\nConecta el Kindle por USB, copia archivos MP3 en la carpeta music y vuelve a abrir Música.",
        })
        return
    end
    if Musica.activa() and not Musica.emisora() then
        UIManager:show(Reproductor:new{ app = app })
    else
        UIManager:show(Canciones:new{ app = app })
    end
end

return M
