--[[--
Lista de notas con dos pestañas (edición legacy: K4, K5…; diseño elegido por el usuario el
2026-11-30). Con el mismo estilo que la ficha de Ajustes de lectura:

  * barra de arriba con «Notas» centrado, la hora, el Wi-Fi y la batería (sin el icono del panel);
  * la píldora de las pestañas (fic_pastilla_*.svg): las notas del pasaje abierto y Todas, cada una
    con su número;
  * cada nota es una tarjeta: el título, su referencia (con el rango, si lo tiene) y la fecha, y dos
    líneas del texto; la enfocada va en gris, con el texto en negro;
  * en la pestaña del pasaje, la última fila es «+ Nueva nota en …» (un óvalo); sin notas, un aviso
    con ese óvalo y el atajo a las demás notas;
  * una línea de ayuda con las teclas abajo.

Teclas: ◀ ▶ cambian de pestaña, ▲ ▼ de una nota a otra, las laterales pasan página, Press abre la
nota (o crea una), Menu: más opciones, Back vuelve a la Biblia.

La nota abierta se ve en bsh_k3_notas (solo_nota): Back, borrarla o «Volver a la lista» vuelven aquí.
--]]--

local Blitbuffer = require("ffi/blitbuffer")
local ButtonDialog = require("ui/widget/buttondialog")
local CenterContainer = require("ui/widget/container/centercontainer")
local Device = require("device")
local Font = require("ui/font")
local FrameContainer = require("ui/widget/container/framecontainer")
local Geom = require("ui/geometry")
local HorizontalGroup = require("ui/widget/horizontalgroup")
local HorizontalSpan = require("ui/widget/horizontalspan")
local InputContainer = require("ui/widget/container/inputcontainer")
local LineWidget = require("ui/widget/linewidget")
local OverlapGroup = require("ui/widget/overlapgroup")
local RightContainer = require("ui/widget/container/rightcontainer")
local Size = require("ui/size")
local TextBoxWidget = require("ui/widget/textboxwidget")
local TextWidget = require("ui/widget/textwidget")
local UIManager = require("ui/uimanager")
local VerticalGroup = require("ui/widget/verticalgroup")
local VerticalSpan = require("ui/widget/verticalspan")
local Libros = require("bsh_libros")
local Marcas = require("bsh_marcas")
local Compartidas = require("bsh_notas")
local Svg = require("bsh_k3_svg")
local Visor = require("bsh_k3_visor")
local Input = Device.input
local Screen = Device.screen

local NEGRO, BLANCO = Blitbuffer.COLOR_BLACK, Blitbuffer.COLOR_WHITE
-- la tarjeta elegida: fondo gris con el texto en negro (como el foco de los visores; en negro, el
-- texto de la tarjeta se leía peor)
local GRIS = Blitbuffer.COLOR_GRAY_B or Blitbuffer.COLOR_LIGHT_GRAY
local MESES = { "ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sep", "oct", "nov", "dic" }

local function px(n) return Screen:scaleBySize(n) end

local function texto(t, tam, color, cara, max)
    return TextWidget:new{ text = t, face = cara or Font:getFace("cfont", tam), bold = true,
        fgcolor = color or NEGRO, max_width = max }
end

local function centrado(w, h, widget)
    return CenterContainer:new{ dimen = Geom:new{ w = w, h = h }, widget }
end

--- «Juan 2:13-17», «Juan 2» o nil (nota libre). abreviado: «Jn 2:17» (para las pestañas).
local function referencia(libro, cap, verso, hasta, abreviado)
    if not libro then return nil end
    local ref = (abreviado and Libros.abreviatura(libro) or Libros.nombre(libro)) .. " " .. cap
    if verso then
        ref = ref .. ":" .. verso
        if hasta and hasta > verso then ref = ref .. "-" .. hasta end
    end
    return ref
end

local function fecha(t)
    if not t then return "" end
    local d = os.date("*t", t)
    local hoy = os.date("*t")
    return d.day .. " " .. MESES[d.month] .. (d.year ~= hoy.year and (" " .. d.year) or "")
end

local Lista = InputContainer:extend{
    name = "bsh_k3_notas_lista",
    covers_fullscreen = true,
    app = nil,
    usuario = nil,
    biblia = nil,
    libro = nil, capitulo = nil, verso = nil, -- el pasaje abierto en la Biblia
    pestana = "pasaje", -- o "todas"
    foco = 1, -- en la página (1 = la primera tarjeta o fila)
    pagina = 1,
}

function Lista:init()
    self.dimen = Geom:new{ x = 0, y = 0, w = Screen:getWidth(), h = Screen:getHeight() }
    if Device:hasKeys() then
        self.key_events.Cerrar = { { Input.group.Back } }
        self.key_events.Menu = { { "Menu" } }
        self.key_events.Arriba = { { "Up" } }
        self.key_events.Abajo = { { "Down" } }
        self.key_events.Izquierda = { { "Left" } }
        self.key_events.Derecha = { { "Right" } }
        self.key_events.Activar = { { "Press" } }
        self.key_events.Siguiente = { { Input.group.PgFwd } }
        self.key_events.Anterior = { { Input.group.PgBack } }
    end
    -- lo de BSH Notes que haya cambiado desde el PC o desde otro editor
    if self.usuario:sincronizar() then self.cambiaron = true end
    self.al_cambiar = function() self.cambiaron = true end
    if not self.libro then self.pestana = "todas" end
    self:leer()
    -- sin notas del pasaje, se abre igual en su pestaña (con el aviso y «Nueva nota»)
    self:construir()
end

--- Las notas de las dos pestañas (se vuelven a leer tras cada cambio).
function Lista:leer()
    self.del_pasaje = self.libro and self.usuario:notasDe(self.libro, self.capitulo, self.verso) or {}
    self.todas = self.usuario:todasLasNotas()
end

function Lista:refPasaje(abreviado)
    return referencia(self.libro, self.capitulo, self.verso, nil, abreviado)
end

--- Las filas enfocables de la pestaña: las notas y, en la del pasaje, «Nueva nota».
function Lista:filas()
    local filas = {}
    local notas = self.pestana == "pasaje" and self.del_pasaje or self.todas
    for _, n in ipairs(notas) do filas[#filas + 1] = { nota = n } end
    if self.pestana == "pasaje" or #notas == 0 then
        filas[#filas + 1] = { nueva = true }
    end
    return filas, #notas
end

--- Barra ---------------------------------------------------------------------------------

--- «Notas» centrado en toda la pantalla y, a la derecha, la hora, el Wi-Fi y la batería (como en
-- los visores, con su refresco de cada minuto).
function Lista:barra(screen_w)
    local relleno = Size.padding.large
    local grupo = self:grupoEstado()
    self.estado_widget = RightContainer:new{
        dimen = Geom:new{ w = grupo:getSize().w + px(24), h = grupo:getSize().h }, grupo }
    local titulo = texto("Notas", 20)
    local alto = math.max(titulo:getSize().h + 2 * Size.padding.small, px(32)) + 2 * Size.padding.default
    local d = self.estado_widget.dimen
    self.zona_estado = Geom:new{ x = screen_w - relleno - d.w, y = math.floor((alto - d.h) / 2), w = d.w, h = d.h }
    return VerticalGroup:new{ align = "left",
        OverlapGroup:new{ dimen = Geom:new{ w = screen_w, h = alto },
            centrado(screen_w, alto, titulo),
            RightContainer:new{ dimen = Geom:new{ w = screen_w - relleno, h = alto }, self.estado_widget },
        },
        LineWidget:new{ dimen = Geom:new{ w = screen_w, h = Size.line.thick * 2 } },
    }
end

-- la hora, el Wi-Fi y la batería, con su refresco de cada minuto: los mismos del visor (actualizarEstado
-- llama a self:grupoEstado, así que también tiene que estar aquí)
Lista.grupoEstado = Visor.grupoEstado
Lista.actualizarEstado = Visor.actualizarEstado
Lista.programarEstado = Visor.programarEstado
Lista.onNetworkConnected = Visor.onNetworkConnected
Lista.onNetworkDisconnected = Visor.onNetworkDisconnected

--- Pestañas, tarjetas y pie -------------------------------------------------------------

local PASTILLA_W, PASTILLA_H = 330, 43

function Lista:pestanas()
    local w, h = px(PASTILLA_W), px(PASTILLA_H)
    local margen = math.floor(w * 9 / 400)
    local seg = math.floor((w - 2 * margen) / 2)
    local izquierda = self.pestana == "pasaje"
    local nombres = {
        self.libro and (self:refPasaje(true) .. " · " .. #self.del_pasaje) or "Pasaje",
        "Todas · " .. #self.todas,
    }
    local partes = HorizontalGroup:new{ align = "center", HorizontalSpan:new{ width = margen } }
    for i, t in ipairs(nombres) do
        local activa = (i == 1) == izquierda
        partes[#partes + 1] = centrado(seg, h, texto(t, 15, activa and BLANCO or NEGRO, nil, seg - px(10)))
    end
    return OverlapGroup:new{ dimen = Geom:new{ w = w, h = h },
        Svg.Icono:new{ nombre = izquierda and "fic_pastilla_izq" or "fic_pastilla_der", w = w, h = h },
        partes,
    }
end

--- Una tarjeta: título, referencia y fecha, y dos líneas del texto. Todas del mismo alto.
function Lista:tarjeta(n, enfocada)
    local color = NEGRO
    local fondo = enfocada and GRIS or BLANCO
    local util = self.util
    local extracto = Marcas.plano((n.cuerpo or ""):gsub("^%s*[^\n]*\n?", "", 1))
    local meta = (referencia(n.libro, n.capitulo, n.verso, n.verso_hasta) or "Nota libre") .. " · " .. fecha(n.editada)
    return FrameContainer:new{
        bordersize = 0, margin = 0, padding = Size.padding.default, padding_left = self.lado,
        padding_right = self.lado, background = fondo,
        VerticalGroup:new{ align = "left",
            texto(n.titulo or "", 18, color, nil, util),
            texto(meta, 13, color, nil, util),
            VerticalSpan:new{ width = Size.padding.small },
            TextBoxWidget:new{ text = extracto ~= "" and extracto or " ", face = Font:getFace("NotoSerif-Regular.ttf", 14),
                bold = true, fgcolor = color, bgcolor = fondo, width = util,
                height = self.alto_extracto, height_overflow_show_ellipsis = true },
        },
    }
end

--- La fila «+ Nueva nota en …» (un óvalo centrado): en negro si está enfocada.
--- El botón «+ Nueva nota en …»: a la medida del texto, solo con borde negro redondeado (sin relleno:
-- el texto siempre se lee). Enfocado, el borde es más grueso; el tamaño no cambia.
function Lista:filaNueva(enfocada)
    local t = self.pestana == "pasaje" and self.libro and ("+ Nueva nota en " .. self:refPasaje()) or "+ Nueva nota libre"
    local etiqueta = texto(t, 16, NEGRO, nil, self.util - px(60))
    local fino, grueso = Size.border.thick, px(4)
    local borde = enfocada and grueso or fino
    local alto = etiqueta:getSize().h + 2 * px(9) + 2 * grueso
    local boton = FrameContainer:new{
        bordersize = borde, radius = math.floor(alto / 2), margin = 0, color = NEGRO, background = BLANCO,
        padding = 0, padding_top = px(9) + grueso - borde, padding_bottom = px(9) + grueso - borde,
        padding_left = px(24) + grueso - borde, padding_right = px(24) + grueso - borde,
        etiqueta,
    }
    return FrameContainer:new{ bordersize = 0, margin = 0, padding = Size.padding.default,
        padding_left = self.lado, padding_right = self.lado,
        centrado(self.util, boton:getSize().h, boton) }
end

--- Aviso de la pestaña sin notas.
function Lista:vacio()
    local grupo = VerticalGroup:new{ align = "center" }
    local aviso = self.pestana == "pasaje" and ("Aún no hay notas para " .. self:refPasaje())
        or "Aún no tienes notas"
    grupo[#grupo + 1] = VerticalSpan:new{ width = px(36) }
    grupo[#grupo + 1] = TextBoxWidget:new{ text = aviso, face = Font:getFace("NotoSerif-Bold.ttf", 18), bold = true,
        alignment = "center", width = self.util }
    grupo[#grupo + 1] = VerticalSpan:new{ width = px(16) }
    return grupo
end

function Lista:ayuda(total_paginas)
    local filas = self:filas()
    local actual = filas[(self.pagina - 1) * self.por_pagina + self.foco]
    local press = actual and actual.nueva and "Press crea" or "Press abre"
    local t = "◀ ▶ pestaña · ▲ ▼ nota · " .. press .. " · Menu más"
    if total_paginas > 1 then t = "Pág. " .. self.pagina .. " de " .. total_paginas .. " · " .. t end
    return texto(t, 13, NEGRO, nil, self.util)
end

--- Pantalla ------------------------------------------------------------------------------

function Lista:medir(screen_w, screen_h, alto_barra, alto_pestanas, alto_ayuda)
    self.lado = px(22)
    self.util = screen_w - 2 * self.lado
    if not self.alto_extracto then
        local prueba = TextBoxWidget:new{ text = "A\nA", face = Font:getFace("NotoSerif-Regular.ttf", 14),
            bold = true, width = self.util }
        self.alto_extracto = prueba:getSize().h
        if prueba.free then prueba:free() end
    end
    local ejemplo = self:tarjeta({ titulo = "A", cuerpo = "A\nA", editada = os.time() }, false)
    self.alto_tarjeta = ejemplo:getSize().h + Size.line.medium
    local libre = screen_h - alto_barra - alto_pestanas - alto_ayuda - Size.line.medium - px(64)
    self.por_pagina = math.max(1, math.floor(libre / self.alto_tarjeta))
end

function Lista:construir()
    local screen_w, screen_h = Screen:getWidth(), Screen:getHeight()
    local barra = self:barra(screen_w)
    local pestanas = FrameContainer:new{ bordersize = 0, margin = 0, padding = Size.padding.large,
        padding_bottom = Size.padding.default, centrado(screen_w - 2 * Size.padding.large, px(PASTILLA_H), self:pestanas()) }
    local alto_ayuda = texto("Pág.", 13):getSize().h + 2 * Size.padding.default
    self:medir(screen_w, screen_h, barra:getSize().h, pestanas:getSize().h, alto_ayuda)
    local filas, n_notas = self:filas()
    local paginas = math.max(1, math.ceil(#filas / self.por_pagina))
    self.pagina = math.max(1, math.min(self.pagina, paginas))
    local desde = (self.pagina - 1) * self.por_pagina + 1
    local hasta = math.min(#filas, desde + self.por_pagina - 1)
    self.foco = math.max(1, math.min(self.foco, hasta - desde + 1))
    self.en_pagina = hasta - desde + 1

    local cuerpo = VerticalGroup:new{ align = "left" }
    if n_notas == 0 then cuerpo[#cuerpo + 1] = centrado(screen_w, self:vacio():getSize().h, self:vacio()) end
    for i = desde, hasta do
        local f = filas[i]
        local enfocada = i - desde + 1 == self.foco
        if f.nota then
            cuerpo[#cuerpo + 1] = LineWidget:new{ dimen = Geom:new{ w = screen_w, h = Size.line.medium }, background = NEGRO }
            cuerpo[#cuerpo + 1] = self:tarjeta(f.nota, enfocada)
        else
            if n_notas > 0 then
                cuerpo[#cuerpo + 1] = LineWidget:new{ dimen = Geom:new{ w = screen_w, h = Size.line.medium }, background = NEGRO }
            end
            cuerpo[#cuerpo + 1] = VerticalSpan:new{ width = Size.padding.default }
            cuerpo[#cuerpo + 1] = self:filaNueva(enfocada)
            if n_notas == 0 and self.pestana == "pasaje" and #self.todas > 0 then
                cuerpo[#cuerpo + 1] = VerticalSpan:new{ width = Size.padding.large }
                cuerpo[#cuerpo + 1] = centrado(screen_w, texto("A", 15):getSize().h,
                    texto("▶ Ver todas tus notas (" .. #self.todas .. ")", 15))
            end
        end
    end
    -- la ayuda, al fondo de la pantalla, bajo una línea que la separa de la lista
    local ayuda = self:ayuda(paginas)
    local linea = Size.line.medium
    local relleno = math.max(0, screen_h - barra:getSize().h - pestanas:getSize().h - cuerpo:getSize().h
        - linea - alto_ayuda)
    self[1] = FrameContainer:new{
        width = screen_w, height = screen_h, background = BLANCO, bordersize = 0, padding = 0, margin = 0,
        VerticalGroup:new{ align = "left",
            barra,
            pestanas,
            cuerpo,
            VerticalSpan:new{ width = relleno },
            LineWidget:new{ dimen = Geom:new{ w = screen_w, h = linea }, background = NEGRO },
            centrado(screen_w, alto_ayuda, ayuda),
        },
    }
end

function Lista:refrescar()
    self:construir()
    UIManager:setDirty(self, "ui")
end

function Lista:onShow()
    self:programarEstado()
    UIManager:setDirty(self, "ui")
end

--- Teclas --------------------------------------------------------------------------------

function Lista:cambiarPestana(p)
    if not self.libro or self.pestana == p then return true end
    self.pestana, self.pagina, self.foco = p, 1, 1
    self:refrescar()
    return true
end

function Lista:onIzquierda() return self:cambiarPestana("pasaje") end
function Lista:onDerecha() return self:cambiarPestana("todas") end

function Lista:moverFoco(s)
    local filas = self:filas()
    local i = (self.pagina - 1) * self.por_pagina + self.foco + s
    if i < 1 or i > #filas then return true end
    self.pagina = math.floor((i - 1) / self.por_pagina) + 1
    self.foco = i - (self.pagina - 1) * self.por_pagina
    self:refrescar()
    return true
end

function Lista:onArriba() return self:moverFoco(-1) end
function Lista:onAbajo() return self:moverFoco(1) end

function Lista:pasarPagina(s)
    local paginas = math.max(1, math.ceil(#self:filas() / self.por_pagina))
    local p = math.max(1, math.min(paginas, self.pagina + s))
    if p == self.pagina then return true end
    self.pagina, self.foco = p, 1
    self:refrescar()
    return true
end

function Lista:onSiguiente() return self:pasarPagina(1) end
function Lista:onAnterior() return self:pasarPagina(-1) end

function Lista:filaEnfocada()
    return self:filas()[(self.pagina - 1) * self.por_pagina + self.foco]
end

function Lista:onActivar()
    local f = self:filaEnfocada()
    if not f then return true end
    if f.nueva then self:nueva() else self:verNota(f.nota.id) end
    return true
end

function Lista:onCerrar()
    UIManager:close(self)
    return true
end

function Lista:onCloseWidget()
    self.cerrado = true
    if self.reloj then UIManager:unschedule(self.reloj) end
    UIManager:setDirty(nil, "ui")
    if self.cambiaron and self.app and self.app.lector then self.app.lector:actualizarNotas() end
end

--- Acciones ------------------------------------------------------------------------------

--- Vuelve a leer las notas y redibuja; id: la nota que queda enfocada (si está en la pestaña).
function Lista:verLista(id)
    self:leer()
    if id then
        local filas = self:filas()
        for i, f in ipairs(filas) do
            if f.nota and f.nota.id == id then
                self:construir() -- para conocer por_pagina
                self.pagina = math.floor((i - 1) / self.por_pagina) + 1
                self.foco = i - (self.pagina - 1) * self.por_pagina
                break
            end
        end
    end
    self:refrescar()
end

--- Abre una nota en el visor de notas; al volver (Back, borrarla…), esta lista se pone al día.
function Lista:verNota(id)
    local Notas = require("bsh_k3_notas")
    local visor
    visor = Notas:new{
        app = self.app, usuario = self.usuario, biblia = self.biblia,
        libro = self.libro, capitulo = self.capitulo, verso = self.verso, filtro = "todas",
        solo_nota = true,
        al_volver = function(volver_a)
            self.cambiaron = self.cambiaron or visor.cambiaron
            self:verLista(volver_a)
        end,
    }
    UIManager:show(visor)
    visor:verNota(id)
end

function Lista:nueva()
    local libre = self.pestana ~= "pasaje" or not self.libro
    require("bsh_k3_notas").editar{
        usuario = self.usuario, biblia = self.biblia,
        libro = not libre and self.libro or nil,
        capitulo = not libre and self.capitulo or nil,
        verso = not libre and self.verso or nil,
        al_guardar = function(id)
            self.cambiaron = true
            self:leer()
            self:verNota(id)
        end,
    }
end

function Lista:buscar()
    local InputDialog = require("ui/widget/inputdialog")
    local dialogo
    dialogo = InputDialog:new{
        title = "Buscar en las notas",
        input = self.consulta or "",
        buttons = { {
            { text = "Cancelar", id = "close", callback = function() UIManager:close(dialogo) end },
            { text = "Buscar", is_enter_default = true, callback = function()
                local t = dialogo:getInputText()
                UIManager:close(dialogo)
                if t == "" then return end
                self.consulta = t
                -- los resultados, en el visor de notas (Back vuelve aquí)
                local Notas = require("bsh_k3_notas")
                local visor = Notas:new{ app = self.app, usuario = self.usuario, biblia = self.biblia,
                    filtro = "busqueda", consulta = t }
                visor.al_volver_lista = function() self:verLista() end
                UIManager:show(visor)
            end },
        } },
    }
    UIManager:show(dialogo)
    dialogo:onShowKeyboard()
end

-- las del visor de notas que solo usan usuario, verNota, verLista y al_cambiar / avisarCambio
function Lista:avisarCambio() self.cambiaron = true end
do
    local Notas = require("bsh_k3_notas")
    Lista.importarWord = Notas.importarWord
    Lista.importarDocx = Notas.importarDocx
    Lista.editarEnNavegador = Notas.editarEnNavegador
end
Lista.recuperar = Compartidas.Pantalla.recuperar

function Lista:menu()
    local dialogo
    local filas = {}
    local function opcion(t, accion)
        filas[#filas + 1] = { { text = t, callback = function()
            UIManager:close(dialogo)
            accion()
        end } }
    end
    local f = self:filaEnfocada()
    if f and f.nota then opcion("Abrir «" .. f.nota.titulo .. "»", function() self:verNota(f.nota.id) end) end
    if self.libro then opcion("Nueva nota en " .. self:refPasaje(), function()
        self.pestana = "pasaje"
        self:nueva()
    end) end
    opcion("Nueva nota libre", function()
        self.pestana = "todas"
        self:nueva()
    end)
    opcion("Buscar en las notas…", function() self:buscar() end)
    opcion("Importar bosquejo de Word…", function() self:importarWord() end)
    opcion("Editar notas desde el navegador…", function() self:editarEnNavegador() end)
    opcion("Respaldar todas", function()
        Compartidas.respaldar{ usuario = self.usuario, lista = self.usuario:todasLasNotas() }
    end)
    opcion("Recuperar una nota borrada…", function() self:recuperar() end)
    opcion("Volver a la Biblia", function() UIManager:close(self) end)
    dialogo = ButtonDialog:new{ title = "Notas", title_align = "center", buttons = filas }
    UIManager:show(dialogo)
end

function Lista:onMenu()
    self:menu()
    return true
end

-- los ajustes de lectura no cambian esta lista (sus letras son fijas)
function Lista:aplicarAjustes() end

return Lista
