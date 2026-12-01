--[[--
Panel lateral de la Biblia para el Kindle 3: ocupa ⅔ del ancho, debajo de la barra, encima del
lector. Es una ventana aparte: abrirlo o cerrarlo no vuelve a maquetar el capítulo de detrás.

Una sola tabla de botones (un solo foco): el D-Pad recorre las opciones, Press elige y Menu o Back
cierran. Cada opción cierra el panel antes de hacer lo suyo.

Si las opciones no caben en la pantalla, el panel muestra las que caben y avisa abajo «▼ más
opciones» (y arriba «▲ más opciones» desde la segunda tanda). Bajar desde la última visible pasa a
las siguientes; subir desde la primera vuelve a las anteriores. Desde la última de todas, abajo
vuelve a la primera (y al revés), como en una lista que da la vuelta.

    UIManager:show(Panel:new{ titulo = "Para Juan 3:16", opciones = { { texto, accion }, … },
        arriba = alto de la barra }, nil, nil, 0, alto de la barra)
--]]--

local Blitbuffer = require("ffi/blitbuffer")
local ButtonTable = require("ui/widget/buttontable")
local Device = require("device")
local Font = require("ui/font")
local FrameContainer = require("ui/widget/container/framecontainer")
local Geom = require("ui/geometry")
local HorizontalGroup = require("ui/widget/horizontalgroup")
local InputContainer = require("ui/widget/container/inputcontainer")
local LineWidget = require("ui/widget/linewidget")
local Size = require("ui/size")
local TextBoxWidget = require("ui/widget/textboxwidget")
local TextWidget = require("ui/widget/textwidget")
local UIManager = require("ui/uimanager")
local UI = require("bsh_ui")
local VerticalGroup = require("ui/widget/verticalgroup")
local VerticalSpan = require("ui/widget/verticalspan")
local Input = Device.input
local Screen = Device.screen

local Panel = InputContainer:extend{
    name = "bsh_k3_panel",
    titulo = "",
    opciones = nil,
    arriba = 0, -- alto de la barra del lector: el panel empieza debajo
    pie = nil, -- texto de ayuda bajo las opciones (p. ej. «Para salir presione Back»)
}

function Panel:init()
    local screen_w, screen_h = Screen:getWidth(), Screen:getHeight()
    self.ancho = math.floor(screen_w * 2 / 3)
    self.borde = Size.border.window * 2
    self.interior = self.ancho - self.borde
    self.relleno = Size.padding.large
    self.alto = screen_h - self.arriba
    self.dimen = Geom:new{ x = 0, y = self.arriba, w = self.ancho, h = self.alto }
    if Device:hasKeys() then
        self.key_events.Cerrar = { { Input.group.Back }, { "Menu" } }
    end
    self.total = #(self.opciones or {})
    self.cara_aviso = Font:getFace("x_smallinfofont")
    self:calcularPagina()
    self:construir(1, 1)
end

--- Cuántas opciones caben de una vez (todas, si caben).
function Panel:calcularPagina()
    local titulo = TextWidget:new{ text = self.titulo ~= "" and self.titulo or " ", face = self.cara_aviso }
    local alto_aviso = TextWidget:new{ text = "▼", face = self.cara_aviso }:getSize().h
    local libre = self.alto - 2 * self.relleno - titulo:getSize().h - self.relleno
    if self.pie then libre = libre - self.relleno - self:armarPie():getSize().h end
    local completa = self:armarTabla(1, self.total, 1)
    if completa:getSize().h <= libre then
        self.por_pagina = math.max(1, self.total)
        return
    end
    -- con avisos arriba y abajo (siempre reservados, para que las opciones no salten de sitio)
    libre = libre - 2 * (alto_aviso + Size.padding.small)
    local n = math.max(1, math.floor(self.total * libre / completa:getSize().h))
    while n > 1 and self:armarTabla(1, n, 1):getSize().h > libre do n = n - 1 end
    self.por_pagina = n
end

--- La tabla de botones de las opciones desde..hasta, con el foco en la fila `foco` (1 = la primera).
function Panel:armarTabla(desde, hasta, foco)
    local filas = {}
    for i = desde, hasta do
        local o = self.opciones[i]
        local accion = o[2]
        filas[#filas + 1] = { { text = o[1], align = "left", callback = function()
            UIManager:close(self)
            accion()
        end } }
    end
    return ButtonTable:new{ width = self.interior - 2 * self.relleno, show_parent = self, buttons = filas,
        selected = { x = 1, y = foco } }
end

--- El texto de ayuda bajo las opciones (sin foco: no es una opción).
function Panel:armarPie()
    return TextBoxWidget:new(UI.tenue{ text = self.pie, face = self.cara_aviso,
        width = self.interior - 2 * self.relleno })
end

local function aviso(self, texto)
    return FrameContainer:new{ padding = 0, padding_top = Size.padding.small, bordersize = 0,
        TextWidget:new(UI.tenue{ text = texto, face = self.cara_aviso,
            max_width = self.interior - 2 * self.relleno }) }
end

--- Arma el panel con la tanda que empieza en `inicio` y el foco en la fila `foco` de esa tanda.
function Panel:construir(inicio, foco)
    self.inicio = inicio
    local fin = math.min(self.total, inicio + self.por_pagina - 1)
    self.tabla = self:armarTabla(inicio, fin, foco)
    local paginado = self.por_pagina < self.total
    local contenido = VerticalGroup:new{
        align = "left",
        TextWidget:new(UI.tenue{ text = self.titulo, face = self.cara_aviso,
            max_width = self.interior - 2 * self.relleno }),
        VerticalSpan:new{ width = self.relleno },
    }
    if paginado then contenido[#contenido + 1] = aviso(self, inicio > 1 and "▲ más opciones" or " ") end
    contenido[#contenido + 1] = self.tabla
    if paginado then contenido[#contenido + 1] = aviso(self, fin < self.total and "▼ más opciones" or " ") end
    if self.pie then
        contenido[#contenido + 1] = VerticalSpan:new{ width = self.relleno }
        contenido[#contenido + 1] = self:armarPie()
    end

    -- en los bordes de la tanda, el D-Pad pasa a la siguiente o a la anterior
    local mover = self.tabla.onFocusMove
    local filas = fin - inicio + 1
    self.tabla.onFocusMove = function(t, args)
        local dy = args[2] or 0
        local y = t.selected and t.selected.y or 1
        if paginado and dy > 0 and y >= filas then
            return self:irA(fin < self.total and fin + 1 or 1, 1)
        elseif paginado and dy < 0 and y <= 1 then
            if inicio > 1 then return self:irA(math.max(1, inicio - self.por_pagina), nil) end
            return self:irA(self:inicioUltima(), nil)
        end
        return mover(t, args)
    end

    self[1] = FrameContainer:new{
        width = self.ancho, height = self.alto,
        padding = 0, margin = 0, bordersize = 0,
        background = Blitbuffer.COLOR_WHITE,
        HorizontalGroup:new{
            align = "top",
            FrameContainer:new{
                width = self.interior, height = self.alto, padding = self.relleno, bordersize = 0,
                contenido,
            },
            LineWidget:new{ dimen = Geom:new{ w = self.borde, h = self.alto } },
        },
    }
end

--- Dónde empieza la última tanda.
function Panel:inicioUltima()
    local n = self.por_pagina
    return math.floor((self.total - 1) / n) * n + 1
end

--- Muestra otra tanda. foco nil = la última opción de la tanda (al subir).
function Panel:irA(inicio, foco)
    local fin = math.min(self.total, inicio + self.por_pagina - 1)
    self:free()
    self:construir(inicio, foco or (fin - inicio + 1))
    UIManager:setDirty(self, function() return "ui", self.dimen end)
    return true
end

--- La opción enfocada (índice en self.opciones).
function Panel:enfocada()
    local y = self.tabla.selected and self.tabla.selected.y or 1
    return self.inicio + y - 1
end

function Panel:onShow()
    UIManager:setDirty(self, function() return "ui", self.dimen end)
    return true
end

--- Al cerrarse, se repinta y refresca solo su zona: el texto de detrás no cambió.
function Panel:onCloseWidget()
    local zona = self.dimen
    UIManager:setDirty(nil, function() return "ui", zona end)
end

function Panel:onCerrar()
    UIManager:close(self)
    return true
end

return Panel
