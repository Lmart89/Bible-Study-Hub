--[[--
Vista previa de versículos (y de cualquier HTML corto) como ficha flotante, en la edición legacy
(K4, K5…). Reemplaza a UI.vistaPrevia con el mismo estilo que la ficha de Ajustes de lectura
(diseño elegido por el usuario el 2026-11-30):

  * la referencia centrada en serif, sin ✕ (no se puede tocar: se cierra con Back);
  * el alto se ajusta al texto (de un mínimo a un máximo; si no cabe, por páginas);
  * los botones son óvalos SVG del mismo ancho, centrados: solo con contorno y el elegido en negro;
  * una línea de ayuda con las teclas (y la página, si hay más de una).

Teclas: ◀ ▶ eligen botón, Press lo pulsa, las teclas laterales (o ▲ ▼) pasan página, Back cierra.
Se activa con UI.vistaPrevia = require("bsh_k3_previa").abrir (bsh_k3_app, si la edición lo pide).
Recibe lo mismo que UI.vistaPrevia: { titulo, html, ajustes, alto, botones = { { texto, callback } } }.
--]]--

local Blitbuffer = require("ffi/blitbuffer")
local CenterContainer = require("ui/widget/container/centercontainer")
local Device = require("device")
local Font = require("ui/font")
local FrameContainer = require("ui/widget/container/framecontainer")
local Geom = require("ui/geometry")
local HorizontalGroup = require("ui/widget/horizontalgroup")
local HorizontalSpan = require("ui/widget/horizontalspan")
local InputContainer = require("ui/widget/container/inputcontainer")
local LineWidget = require("ui/widget/linewidget")
local ScrollHtmlWidget = require("ui/widget/scrollhtmlwidget")
local Size = require("ui/size")
local TextWidget = require("ui/widget/textwidget")
local UIManager = require("ui/uimanager")
local VerticalGroup = require("ui/widget/verticalgroup")
local VerticalSpan = require("ui/widget/verticalspan")
local Ajustes = require("bsh_ajustes_lectura")
local Svg = require("bsh_k3_svg")
local Input = Device.input
local Screen = Device.screen

local NEGRO, BLANCO = Blitbuffer.COLOR_BLACK, Blitbuffer.COLOR_WHITE

-- todo en negro: también los avisos («La Biblia no está abierta»), que en touch van en gris
local CSS = [[
@page { margin: 0; }
body { margin: 0; line-height: 1.4; text-align: justify; }
p { margin: 0 0 0.4em 0; }
p.aviso { color: black; font-weight: bold; font-style: italic; }
a { color: black; }
]]

-- altos que se prueban para el texto (fracción de la pantalla): el primero en el que cabe entero;
-- si no cabe ni en el último, ese y por páginas
local ALTOS = { 0.16, 0.26, 0.38, 0.5 }

local Previa = InputContainer:extend{
    name = "bsh_k3_previa",
    titulo = "",
    html = "",
    ajustes = nil,
    alto = nil, -- alto máximo (fracción de la pantalla), como en UI.vistaPrevia
    botones = nil,
    boton = 1, -- el elegido
}

function Previa.abrir(o)
    local p = Previa:new(o)
    UIManager:show(p, "ui", p.tarjeta.dimen)
    return p
end

local function px(n) return Screen:scaleBySize(n) end

local function texto(t, tam, color, cara, max)
    return TextWidget:new{ text = t, face = cara or Font:getFace("cfont", tam), bold = true,
        fgcolor = color or NEGRO, max_width = max }
end

local function centrado(w, h, widget)
    return CenterContainer:new{ dimen = Geom:new{ w = w, h = h }, widget }
end

function Previa:init()
    local screen_w = Screen:getWidth()
    self.ancho = math.floor(screen_w * 0.86)
    self.lado = px(22)
    self.util = self.ancho - 2 * Size.border.thick - 2 * self.lado
    self.botones = (self.botones and #self.botones > 0) and self.botones or { { texto = "Cerrar" } }
    self.boton = math.max(1, math.min(self.boton or 1, #self.botones))
    self:armarTexto()
    if Device:hasKeys() then
        self.key_events.Cerrar = { { Input.group.Back }, { "Menu" } }
        self.key_events.Izquierda = { { "Left" } }
        self.key_events.Derecha = { { "Right" } }
        self.key_events.Activar = { { "Press" } }
        self.key_events.Siguiente = { { Input.group.PgFwd }, { "Down" } }
        self.key_events.Anterior = { { Input.group.PgBack }, { "Up" } }
    end
    self:construir()
end

--- El texto (ScrollHtmlWidget) con el alto justo: se prueba de menor a mayor.
function Previa:armarTexto()
    local a = self.ajustes or Ajustes.leer("biblia")
    local h_pantalla = Screen:getHeight()
    local maximo = self.alto or ALTOS[#ALTOS]
    for i, f in ipairs(ALTOS) do
        local ultimo = i == #ALTOS or ALTOS[i + 1] > maximo
        if f <= maximo or i == 1 then
            local vista = ScrollHtmlWidget:new{
                html_body = self.html or "",
                css = CSS .. Ajustes.css(a),
                default_font_size = Ajustes.letra(a),
                width = self.util,
                height = math.floor(h_pantalla * math.min(f, maximo)),
                dialog = self,
            }
            if ultimo or (vista.htmlbox_widget.page_count or 1) <= 1 then
                self.vista = vista
                return
            end
            if vista.htmlbox_widget.freeBb then vista.htmlbox_widget:freeBb() end
        end
    end
end

function Previa:paginas()
    local h = self.vista.htmlbox_widget
    return h.page_number or 1, math.max(1, h.page_count or 1)
end

--- La línea de ayuda: la página (si hay más de una) y las teclas.
function Previa:ayuda()
    local pag, total = self:paginas()
    local elegido = self.botones[self.boton].texto
    local press = elegido == "Cerrar" and "Press cierra" or "Press abre"
    local lineas = VerticalGroup:new{ align = "center" }
    if total > 1 then
        lineas[#lineas + 1] = texto("Página " .. pag .. " de " .. total .. " · teclas laterales pasan página", 13,
            NEGRO, nil, self.util)
    end
    lineas[#lineas + 1] = texto((#self.botones > 1 and "◀ ▶ elige botón · " or "") .. press .. " · Back cierra", 13,
        NEGRO, nil, self.util)
    return lineas
end

function Previa:construir()
    local util = self.util
    local interior = util + 2 * self.lado
    -- cabecera: la referencia centrada, en serif
    local titulo = texto(self.titulo or "", nil, NEGRO, Font:getFace("NotoSerif-Bold.ttf", 22), util)
    -- pie: los óvalos centrados; sin elegir, solo contorno
    local fila = HorizontalGroup:new{ align = "center" }
    for i, b in ipairs(self.botones) do
        if i > 1 then fila[#fila + 1] = HorizontalSpan:new{ width = px(20) } end
        fila[#fila + 1] = Svg.ovalo(b.texto, i == self.boton, px(#self.botones > 1 and 170 or 150), px(40))
    end
    local ayuda = self:ayuda()
    local grupo = VerticalGroup:new{ align = "left",
        FrameContainer:new{ bordersize = 0, margin = 0, padding = Size.padding.large,
            padding_left = self.lado, padding_right = self.lado,
            centrado(util, titulo:getSize().h, titulo) },
        LineWidget:new{ dimen = Geom:new{ w = interior, h = Size.line.medium }, background = NEGRO },
        FrameContainer:new{ bordersize = 0, margin = 0, padding = Size.padding.large,
            padding_left = self.lado, padding_right = self.lado, self.vista },
        LineWidget:new{ dimen = Geom:new{ w = interior, h = Size.line.medium }, background = NEGRO },
        FrameContainer:new{ bordersize = 0, margin = 0, padding = Size.padding.large,
            padding_left = self.lado, padding_right = self.lado,
            VerticalGroup:new{ align = "center",
                centrado(util, fila:getSize().h, fila),
                VerticalSpan:new{ width = Size.padding.default },
                centrado(util, ayuda:getSize().h, ayuda),
            } },
    }
    self.tarjeta = FrameContainer:new{
        bordersize = Size.border.thick, radius = Size.radius.window, margin = 0, padding = 0,
        color = NEGRO, background = BLANCO, grupo,
    }
    local w, h = Screen:getWidth(), Screen:getHeight()
    local t = self.tarjeta:getSize()
    self.tarjeta.dimen = Geom:new{ x = math.floor((w - t.w) / 2), y = math.floor((h - t.h) / 2), w = t.w, h = t.h }
    self.dimen = Geom:new{ x = 0, y = 0, w = w, h = h }
    self[1] = CenterContainer:new{ dimen = Geom:new{ w = w, h = h }, self.tarjeta }
end

--- Redibuja la tarjeta (mismo tamaño: el texto conserva su alto) con un refresco sin destello.
function Previa:refrescar()
    self:construir()
    UIManager:setDirty(self, function() return "ui", self.tarjeta.dimen end)
end

function Previa:pasar(s)
    local pag, total = self:paginas()
    local nueva = math.max(1, math.min(total, pag + s))
    if nueva == pag then return true end
    local h = self.vista.htmlbox_widget
    h:setPageNumber(nueva)
    if self.vista._updateScrollBar then self.vista:_updateScrollBar() end
    h:freeBb()
    h:_render()
    self:refrescar()
    return true
end

function Previa:onSiguiente() return self:pasar(1) end
function Previa:onAnterior() return self:pasar(-1) end

function Previa:onIzquierda()
    if #self.botones > 1 and self.boton > 1 then
        self.boton = self.boton - 1
        self:refrescar()
    end
    return true
end

function Previa:onDerecha()
    if #self.botones > 1 and self.boton < #self.botones then
        self.boton = self.boton + 1
        self:refrescar()
    end
    return true
end

function Previa:onActivar()
    local b = self.botones[self.boton]
    self:onCerrar()
    if b and b.callback then b.callback() end
    return true
end

function Previa:onCerrar()
    UIManager:close(self, "ui", self.tarjeta.dimen)
    return true
end

function Previa:onCloseWidget()
    if self.vista and self.vista.htmlbox_widget and self.vista.htmlbox_widget.freeBb then
        self.vista.htmlbox_widget:freeBb()
    end
end

return Previa
