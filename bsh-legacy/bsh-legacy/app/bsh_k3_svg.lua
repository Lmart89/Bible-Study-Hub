--[[--
Iconos SVG de la app (app/iconos/*.svg) pintados como en el reproductor de música: NanoSVG los
rasteriza (en C) una sola vez a su tamaño, se aplanan sobre el color de fondo en el formato de la
pantalla y se guardan; cada pintado después es copiar sus bytes. Así un círculo o una píldora no se
dibujan punto a punto en Lua (lento en los Kindle legacy) y quedan con bordes suaves.

    local Svg = require("bsh_k3_svg")
    Svg.Icono:new{ nombre = "fic_mas", w = 28, h = 28, fondo = Blitbuffer.COLOR_WHITE, respaldo = widget }

Si el SVG no se puede usar (o no hay pantalla, como en las pruebas), se pinta `respaldo` (si lo hay).
--]]--

local Blitbuffer = require("ffi/blitbuffer")
local Device = require("device")
local Geom = require("ui/geometry")
local Widget = require("ui/widget/widget")
local Screen = Device.screen
local ffi_ok, ffi = pcall(require, "ffi")

local Svg = {}

Svg.DIR = ((debug.getinfo(1, "S").source or ""):match("^@(.*)[/\\]") or ".") .. "/iconos/"

local planos = {} -- "nombre|w|h|fondo|impar" → búfer listo para copiar (false si falló)

--- El icono aplanado sobre `fondo`, del tipo de la pantalla. impar: empieza un píxel antes (para
-- copiar bytes enteros en un búfer de 4 bits cuando x es impar); el ancho, siempre par.
local function plano(nombre, w, h, fondo, impar)
    local clave = table.concat({ nombre, w, h, tostring(fondo and fondo.a or fondo), impar and 1 or 0 }, "|")
    local p = planos[clave]
    if p ~= nil then return p or nil end
    planos[clave] = false
    if not Screen.bb or not ffi_ok then return nil end
    local ok, svg = pcall(function()
        return require("ui/renderimage"):renderSVGImageFile(Svg.DIR .. nombre .. ".svg", w, h)
    end)
    if not ok or not svg then
        require("logger").warn("[BSH] icono sin pintar:", nombre, ok and "" or tostring(svg))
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

Svg.Icono = Widget:extend{ nombre = nil, w = 0, h = 0, fondo = Blitbuffer.COLOR_WHITE, respaldo = nil }

function Svg.Icono:getSize() return Geom:new{ w = self.w, h = self.h } end

function Svg.Icono:paintTo(bb, x, y)
    self.dimen = Geom:new{ x = x, y = y, w = self.w, h = self.h }
    if not self.nombre then return end -- hueco invisible
    local t = bb:getType()
    local div = (t == Blitbuffer.TYPE_BB4 and 2) or (t == Blitbuffer.TYPE_BB8 and 1) or nil
    local impar = div == 2 and x % 2 == 1
    local p = plano(self.nombre, self.w, self.h, self.fondo, impar)
    if not p then
        if self.respaldo then self.respaldo:paintTo(bb, x, y) end
        return
    end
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


--- Botón ovalado (fic_ovalo*.svg, 300×80) con su texto encima: negro con letra blanca si está
-- activo; si no, blanco con borde negro. ancho y alto en píxeles (por omisión 150×40 escalados).
function Svg.ovalo(t, activo, ancho, alto)
    local Font = require("ui/font")
    local FrameContainer = require("ui/widget/container/framecontainer")
    local CenterContainer = require("ui/widget/container/centercontainer")
    local OverlapGroup = require("ui/widget/overlapgroup")
    local Size = require("ui/size")
    local TextWidget = require("ui/widget/textwidget")
    local NEGRO, BLANCO = Blitbuffer.COLOR_BLACK, Blitbuffer.COLOR_WHITE
    local w, h = ancho or Screen:scaleBySize(150), alto or Screen:scaleBySize(40)
    local b = Size.border.thick
    local tx = TextWidget:new{ text = t, face = Font:getFace("cfont", 16), bold = true,
        fgcolor = activo and BLANCO or NEGRO, max_width = w - Screen:scaleBySize(24) }
    return OverlapGroup:new{ dimen = Geom:new{ w = w, h = h },
        Svg.Icono:new{ nombre = activo and "fic_ovalo_activo" or "fic_ovalo", w = w, h = h,
            respaldo = FrameContainer:new{ bordersize = b, radius = math.floor(h / 2), margin = 0, padding = 0,
                color = NEGRO, background = activo and NEGRO or BLANCO,
                CenterContainer:new{ dimen = Geom:new{ w = w - 2 * b, h = h - 2 * b },
                    require("ui/widget/verticalspan"):new{ width = 0 } } } },
        CenterContainer:new{ dimen = Geom:new{ w = w, h = h }, tx },
    }
end

return Svg
