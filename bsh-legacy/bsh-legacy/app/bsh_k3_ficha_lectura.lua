--[[--
Ajustes de lectura como ficha flotante (edición legacy: K4, K5…; diseño elegido por el usuario el
2026-11-30). Son los mismos ajustes y el mismo guardado que el cuadro de bsh_ajustes_lectura, en
filas iguales: el nombre a la izquierda y el valor a la derecha, todo en negro y negrita.

  * D-Pad arriba/abajo: de una fila a otra (la enfocada se ve en negro).
  * D-Pad izquierda/derecha: cambia el valor (− / +, o el anterior / siguiente de una lista),
    la sección (Biblia / Otros módulos) o el botón del pie.
  * Press: abre «Tipo de letra» y «Márgenes a medida», pulsa el botón del pie y, en una lista,
    pasa al siguiente valor.
  * Back o Menu: cierra (en «Márgenes a medida», vuelve a la ficha).

Cada cambio se guarda y se aplica al momento (al_cambiar), como en el cuadro de siempre.
La ficha mide lo justo para el nombre más largo y la columna de valores, con los textos separados de
los bordes. Los botones (círculos − y +, flechas ‹ ›, la píldora de las secciones y los óvalos del pie)
son SVG pequeños (app/iconos/fic_*.svg) pintados con bsh_k3_svg, como los del reproductor de música.
--]]--

local Blitbuffer = require("ffi/blitbuffer")
local CenterContainer = require("ui/widget/container/centercontainer")
local RightContainer = require("ui/widget/container/rightcontainer")
local Device = require("device")
local Font = require("ui/font")
local FrameContainer = require("ui/widget/container/framecontainer")
local Geom = require("ui/geometry")
local HorizontalGroup = require("ui/widget/horizontalgroup")
local HorizontalSpan = require("ui/widget/horizontalspan")
local InputContainer = require("ui/widget/container/inputcontainer")
local LineWidget = require("ui/widget/linewidget")
local OverlapGroup = require("ui/widget/overlapgroup")
local Size = require("ui/size")
local TextWidget = require("ui/widget/textwidget")
local UIManager = require("ui/uimanager")
local VerticalGroup = require("ui/widget/verticalgroup")
local VerticalSpan = require("ui/widget/verticalspan")
local Ajustes = require("bsh_ajustes_lectura")
local Icono = require("bsh_k3_svg").Icono
local Input = Device.input
local Screen = Device.screen

local D = Ajustes.DATOS
local NEGRO, BLANCO = Blitbuffer.COLOR_BLACK, Blitbuffer.COLOR_WHITE
-- medidas (en unidades de Screen:scaleBySize, como Size.*)
local LADO = 24 -- margen de los textos a cada lado de una fila
local HUECO = 28 -- espacio mínimo entre el nombre y el valor
local COLUMNA = 196 -- columna de los valores: todas del mismo ancho y terminan en el mismo borde
local CIRCULO = 28 -- botones redondos de − y +, y el sitio de ‹ y ›
local LETRA = 18

local Ficha = InputContainer:extend{
    name = "bsh_k3_ficha_lectura",
    seccion = "biblia", -- la que se muestra
    en = "biblia", -- la pantalla desde la que se abrió
    al_cambiar = nil, -- function(seccion), tras guardar cada cambio
    vista = "principal", -- o "margenes" (márgenes a medida)
    foco = nil, -- fila enfocada
    boton = 2, -- en el pie: 1 Restablecer, 2 Listo
}

--- Abre la ficha. o: { seccion, en, al_cambiar, vista, foco, boton }
function Ficha.abrir(o)
    local f = Ficha:new(o)
    UIManager:show(f, "ui", f.tarjeta.dimen)
    return f
end

local function ajustar(v, minimo, maximo)
    return math.max(minimo, math.min(maximo, v))
end

local function textoInterlineado(v)
    return (string.format("%.2f", v):gsub("0$", ""))
end

function Ficha:init()
    self.a = Ajustes.leer(self.seccion)
    self:armarFilas()
    self:medir()
    self.foco = ajustar(self.foco or 2, 1, #self.filas)
    if not self:enfocable(self.foco) then self.foco = 2 end
    if Device:hasKeys() then
        self.key_events.Cerrar = { { Input.group.Back }, { "Menu" } }
        self.key_events.Arriba = { { "Up" } }
        self.key_events.Abajo = { { "Down" } }
        self.key_events.Izquierda = { { "Left" } }
        self.key_events.Derecha = { { "Right" } }
        self.key_events.Activar = { { "Press" } }
    end
    self:construir()
end

--- Las filas de la vista: cada una con su texto, su valor y lo que hace con las teclas.
function Ficha:armarFilas()
    local a = self.a
    local filas = {}
    if self.vista == "margenes" then
        filas[#filas + 1] = { tipo = "cabecera" }
        for _, m in ipairs({ { "Laterales", "lateral" }, { "Arriba", "superior" }, { "Abajo", "inferior" } }) do
            local k = m[2]
            filas[#filas + 1] = { tipo = "paso", etiqueta = m[1], valor = tostring(a[k]),
                puede_bajar = a[k] > 0, puede_subir = a[k] < D.MARGEN_MAX,
                mover = function(s) a[k] = ajustar(a[k] + s * D.MARGEN_PASO, 0, D.MARGEN_MAX) end }
        end
        filas[#filas + 1] = { tipo = "pie", botones = { "‹ Volver" } }
        self.filas = filas
        return
    end
    filas[#filas + 1] = { tipo = "cabecera" }
    filas[#filas + 1] = { tipo = "paso", etiqueta = "Tamaño de letra", valor = tostring(a.letra),
        puede_bajar = a.letra > D.LETRA_MIN, puede_subir = a.letra < D.LETRA_MAX,
        mover = function(s) a.letra = ajustar(a.letra + s * D.LETRA_PASO, D.LETRA_MIN, D.LETRA_MAX) end }
    filas[#filas + 1] = { tipo = "abrir", etiqueta = "Tipo de letra", valor = Ajustes.nombreFuente(a),
        abrir = function() self:abrirFuentes() end }
    local i_lin = 1
    for i, v in ipairs(D.INTERLINEADOS) do
        if math.abs(v - a.interlineado) < math.abs(D.INTERLINEADOS[i_lin] - a.interlineado) then i_lin = i end
    end
    filas[#filas + 1] = { tipo = "paso", etiqueta = "Interlineado", valor = textoInterlineado(D.INTERLINEADOS[i_lin]),
        puede_bajar = i_lin > 1, puede_subir = i_lin < #D.INTERLINEADOS,
        mover = function(s) a.interlineado = D.INTERLINEADOS[ajustar(i_lin + s, 1, #D.INTERLINEADOS)] end }
    local nombre = Ajustes.nombreMargenes(a)
    local i_mar = 0
    for i, m in ipairs(D.MARGENES) do if m.nombre == nombre then i_mar = i end end
    filas[#filas + 1] = { tipo = "lista", etiqueta = "Márgenes", valor = nombre,
        mover = function(s)
            local n = #D.MARGENES
            local i = i_mar == 0 and (s > 0 and 1 or n) or ((i_mar - 1 + s) % n + 1)
            local m = D.MARGENES[i]
            a.lateral, a.superior, a.inferior = m.lateral, m.superior, m.inferior
        end }
    filas[#filas + 1] = { tipo = "lista", etiqueta = "Alineación",
        valor = a.alineacion == "left" and "A la izquierda" or "Justificado",
        mover = function() a.alineacion = a.alineacion == "left" and "justify" or "left" end }
    filas[#filas + 1] = { tipo = "abrir", etiqueta = "Márgenes a medida", valor = "",
        abrir = function() self:reabrir{ vista = "margenes", foco = 2 } end }
    filas[#filas + 1] = { tipo = "pie", botones = { "Restablecer", "Listo" } }
    self.filas = filas
end

--- Dibujo -------------------------------------------------------------------------------------

local function px(n) return Screen:scaleBySize(n) end

local function texto(t, tam, color, cara, max)
    return TextWidget:new{ text = t, face = cara or Font:getFace("cfont", tam), bold = true,
        fgcolor = color or NEGRO, max_width = max }
end

local function centrado(w, h, widget)
    return CenterContainer:new{ dimen = Geom:new{ w = w, h = h }, widget }
end

local function linea(ancho)
    return LineWidget:new{ dimen = Geom:new{ w = ancho, h = Size.line.medium }, background = NEGRO }
end

--- Un icono SVG de la ficha (app/iconos/fic_*.svg), cuadrado de CIRCULO, con su versión en blanco
-- sobre negro para la fila enfocada. nombre nil: el hueco, invisible. respaldo: el texto, si el SVG
-- no se pudiera pintar.
local function icono(nombre, enfocada, respaldo)
    local d = px(CIRCULO)
    local color = enfocada and BLANCO or NEGRO
    return Icono:new{ nombre = nombre and (nombre .. (enfocada and "_inv" or "")), w = d, h = d,
        fondo = enfocada and NEGRO or BLANCO,
        respaldo = respaldo and centrado(d, d, texto(respaldo, LETRA + 2, color)) }
end

-- óvalos del pie (fic_ovalo*.svg, 300×80) y píldora de las secciones (fic_pastilla_*.svg, 400×64)
local OVALO_W, OVALO_H = 150, 40
local PASTILLA_W, PASTILLA_H = 270, 43

--- Botón ovalado (el pie), común con la vista previa de versículos: bsh_k3_svg.ovalo.
local function ovalo(t, activo)
    return require("bsh_k3_svg").ovalo(t, activo, px(OVALO_W), px(OVALO_H))
end

--- Ancho de la ficha: el justo para el nombre más largo, la columna de valores y los márgenes.
function Ficha:medir()
    local mayor = 0
    for _, f in ipairs(self.filas) do
        if f.etiqueta then
            mayor = math.max(mayor, texto(f.etiqueta, LETRA):getSize().w)
        end
    end
    self.util = mayor + px(HUECO) + px(COLUMNA)
    self.interior = self.util + 2 * px(LADO)
    self.ancho = self.interior + 2 * Size.border.thick
end

--- La píldora de las secciones (fic_pastilla_izq/der.svg): el segmento elegido es un óvalo negro
-- dentro del borde; los nombres van encima, centrados en cada mitad.
function Ficha:pastilla()
    local w, h = px(PASTILLA_W), px(PASTILLA_H)
    local margen = math.floor(w * 9 / 400) -- el borde del SVG hasta cada segmento
    local seg = math.floor((w - 2 * margen) / 2)
    local partes = HorizontalGroup:new{ align = "center", HorizontalSpan:new{ width = margen } }
    for _, s in ipairs(D.ORDEN) do
        local activa = s == self.seccion
        partes[#partes + 1] = centrado(seg, h, texto(D.TITULOS[s], 15, activa and BLANCO or NEGRO, nil, seg - px(8)))
    end
    local izquierda = self.seccion == D.ORDEN[1]
    return OverlapGroup:new{ dimen = Geom:new{ w = w, h = h },
        Icono:new{ nombre = izquierda and "fic_pastilla_izq" or "fic_pastilla_der", w = w, h = h },
        partes,
    }
end

function Ficha:cabecera(enfocada)
    local grupo = VerticalGroup:new{ align = "center" }
    local titulo = Font:getFace("NotoSerif-Bold.ttf", 22)
    if self.vista == "margenes" then
        grupo[1] = texto("Márgenes a medida", nil, NEGRO, titulo)
        grupo[2] = VerticalSpan:new{ width = Size.padding.small }
        grupo[3] = texto(D.TITULOS[self.seccion], 15)
    else
        grupo[1] = texto("Ajustes de lectura", nil, NEGRO, titulo)
        grupo[2] = VerticalSpan:new{ width = Size.padding.default }
        -- con el foco, flechas a los lados (izquierda / derecha cambian de sección)
        local flecha = px(CIRCULO)
        grupo[3] = HorizontalGroup:new{ align = "center",
            centrado(flecha, flecha, texto(enfocada and "◀" or " ", 15)),
            self:pastilla(),
            centrado(flecha, flecha, texto(enfocada and "▶" or " ", 15)),
        }
        if self.en ~= self.seccion then
            grupo[4] = VerticalSpan:new{ width = Size.padding.small }
            grupo[5] = texto(self.seccion == "modulos" and "Se verá en comentarios, diccionarios y notas"
                or "Se verá al volver a la Biblia", 13, NEGRO, nil, self.util)
        end
    end
    return FrameContainer:new{ bordersize = 0, margin = 0, padding = Size.padding.large,
        padding_left = px(LADO), padding_right = px(LADO),
        centrado(self.util, grupo:getSize().h, grupo) }
end

--- La columna del valor: siempre COLUMNA de ancho y CIRCULO de alto.
function Ficha:valor(f, color, fondo)
    local d, w = px(CIRCULO), px(COLUMNA)
    local medio = w - 2 * d
    local enfocada = fondo == NEGRO
    if f.tipo == "paso" then
        return HorizontalGroup:new{ align = "center",
            icono(f.puede_bajar and "fic_menos" or nil, enfocada, "−"),
            centrado(medio, d, texto(f.valor, LETRA, color, nil, medio)),
            icono(f.puede_subir and "fic_mas" or nil, enfocada, "+"),
        }
    elseif f.tipo == "lista" then
        return HorizontalGroup:new{ align = "center",
            icono("fic_izq", enfocada, "‹"),
            centrado(medio, d, texto(f.valor, LETRA, color, nil, medio)),
            icono("fic_der", enfocada, "›"),
        }
    end
    -- abrir: el valor (si lo hay) pegado a la flecha
    return HorizontalGroup:new{ align = "center",
        RightContainer:new{ dimen = Geom:new{ w = w - d, h = d },
            texto(f.valor ~= "" and f.valor or " ", LETRA, color, nil, w - d) },
        icono("fic_der", enfocada, "›"),
    }
end

function Ficha:filaValor(f, enfocada)
    local color = enfocada and BLANCO or NEGRO
    local fondo = enfocada and NEGRO or BLANCO
    local valor = self:valor(f, color, fondo)
    local etiqueta = texto(f.etiqueta, LETRA, color, nil, self.util - valor:getSize().w - px(HUECO))
    return FrameContainer:new{
        bordersize = 0, margin = 0, padding = Size.padding.default,
        padding_left = px(LADO), padding_right = px(LADO), background = fondo,
        HorizontalGroup:new{ align = "center",
            etiqueta,
            HorizontalSpan:new{ width = math.max(0, self.util - etiqueta:getSize().w - valor:getSize().w) },
            valor,
        },
    }
end

function Ficha:pie(f, enfocada)
    local fila = HorizontalGroup:new{ align = "center" }
    if #f.botones == 1 then
        fila[1] = ovalo(f.botones[1], enfocada)
    else
        -- sin foco en el pie, los dos solo con contorno; con foco, el elegido en negro
        fila[1] = ovalo(f.botones[1], enfocada and self.boton == 1)
        fila[2] = HorizontalSpan:new{ width = px(20) }
        fila[3] = ovalo(f.botones[2], enfocada and self.boton == 2)
    end
    local ayuda = texto(self.vista == "margenes" and "◀ ▶ cambia el valor · Back vuelve"
        or "◀ ▶ cambia el valor · Back cierra", 13)
    return FrameContainer:new{ bordersize = 0, margin = 0, padding = Size.padding.large,
        padding_left = px(LADO), padding_right = px(LADO),
        VerticalGroup:new{ align = "center",
            centrado(self.util, fila:getSize().h, fila),
            VerticalSpan:new{ width = Size.padding.default },
            centrado(self.util, ayuda:getSize().h, ayuda),
        } }
end

function Ficha:construir()
    local borde = Size.border.thick
    local interior = self.interior
    local grupo = VerticalGroup:new{ align = "left" }
    for i, f in ipairs(self.filas) do
        local enfocada = i == self.foco
        if f.tipo == "cabecera" then
            grupo[#grupo + 1] = self:cabecera(enfocada)
        else
            grupo[#grupo + 1] = linea(interior)
            grupo[#grupo + 1] = f.tipo == "pie" and self:pie(f, enfocada) or self:filaValor(f, enfocada)
        end
    end
    self.tarjeta = FrameContainer:new{
        bordersize = borde, radius = Size.radius.window, margin = 0, padding = 0,
        color = NEGRO, background = BLANCO, grupo,
    }
    local w, h = Screen:getWidth(), Screen:getHeight()
    local t = self.tarjeta:getSize()
    -- la dimensión de la tarjeta ya centrada (para refrescar solo esa zona)
    self.tarjeta.dimen = Geom:new{ x = math.floor((w - t.w) / 2), y = math.floor((h - t.h) / 2), w = t.w, h = t.h }
    self[1] = CenterContainer:new{ dimen = Geom:new{ w = w, h = h }, self.tarjeta }
end

--- Vuelve a dibujar solo la tarjeta (el tamaño no cambia dentro de una vista).
function Ficha:refrescar()
    self:armarFilas()
    self:construir()
    UIManager:setDirty(self, function() return "ui", self.tarjeta.dimen end)
end

--- Cierra y abre otra ficha (otra vista u otra sección: su alto puede cambiar).
function Ficha:reabrir(cambios)
    local o = { seccion = self.seccion, en = self.en, al_cambiar = self.al_cambiar, vista = self.vista,
        foco = self.foco, boton = self.boton }
    for k, v in pairs(cambios or {}) do o[k] = v end
    UIManager:close(self, "ui", self.tarjeta.dimen)
    return Ficha.abrir(o)
end

--- Guarda los ajustes, los aplica a la pantalla de detrás y redibuja la ficha.
function Ficha:guardar()
    Ajustes.guardar(self.seccion, self.a)
    if self.al_cambiar then self.al_cambiar(self.seccion) end
    self:refrescar()
end

function Ficha:abrirFuentes()
    local o = { seccion = self.seccion, en = self.en, al_cambiar = self.al_cambiar, foco = self.foco }
    UIManager:close(self, "ui", self.tarjeta.dimen)
    Ajustes.dialogoFuentes{ seccion = self.seccion, en = self.en, al_cambiar = self.al_cambiar,
        al_cerrar = function() Ficha.abrir(o) end }
end

--- Teclas -------------------------------------------------------------------------------------

--- La cabecera solo se enfoca en la ficha principal (para cambiar de sección).
function Ficha:enfocable(i)
    return self.filas[i].tipo ~= "cabecera" or self.vista == "principal"
end

function Ficha:moverFoco(s)
    repeat self.foco = (self.foco - 1 + s) % #self.filas + 1 until self:enfocable(self.foco)
    self:refrescar()
    return true
end

function Ficha:onArriba() return self:moverFoco(-1) end
function Ficha:onAbajo() return self:moverFoco(1) end

function Ficha:mover(s)
    local f = self.filas[self.foco]
    if f.tipo == "cabecera" then
        if self.vista ~= "principal" then return true end
        local otra = self.seccion == D.ORDEN[1] and D.ORDEN[2] or D.ORDEN[1]
        self:reabrir{ seccion = otra }
    elseif f.tipo == "pie" then
        if #f.botones > 1 then
            self.boton = s < 0 and 1 or 2
            self:refrescar()
        end
    elseif f.tipo == "paso" or f.tipo == "lista" then
        f.mover(s)
        self:guardar()
    end
    return true
end

function Ficha:onIzquierda() return self:mover(-1) end
function Ficha:onDerecha() return self:mover(1) end

function Ficha:onActivar()
    local f = self.filas[self.foco]
    if f.tipo == "abrir" then
        f.abrir()
    elseif f.tipo == "lista" then
        f.mover(1)
        self:guardar()
    elseif f.tipo == "cabecera" then
        self:mover(1)
    elseif f.tipo == "pie" then
        if self.vista == "margenes" then
            self:reabrir{ vista = "principal", foco = 7 }
        elseif self.boton == 1 then
            for k, v in pairs(D.INICIALES[self.seccion]) do self.a[k] = v end
            self:guardar()
        else
            self:onCerrar()
        end
    end
    return true
end

function Ficha:onCerrar()
    if self.vista == "margenes" then
        self:reabrir{ vista = "principal", foco = 7 }
    else
        UIManager:close(self, "ui", self.tarjeta.dimen)
    end
    return true
end

return Ficha
