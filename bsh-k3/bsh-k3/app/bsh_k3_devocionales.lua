--[[--
Devocional de hoy en el Kindle 3: las mismas fuentes, descargas y días guardados del PW3
(bsh_devocionales, bsh_devocional, bsh_http, bsh_odb), manejados con las teclas.

  * Lista de fuentes y editor de una fuente: D-Pad arriba/abajo de una fila a otra (la enfocada
    se ve sombreada), Press la abre o la cambia, Back vuelve.
  * Día (sobre bsh_k3_visor): D-Pad recorre las citas bíblicas, Press muestra la cita en una
    ventana (las lecturas «La Biblia en un año» abren el capítulo en la Biblia), teclas laterales
    para pasar de página. Menu: elegir otro día, día anterior o siguiente, volver a descargarlo,
    el texto de las lecturas y los ajustes de lectura. Back vuelve a la lista.

Sin pantalla táctil no se puede tocar la ✕ ni el ‹ de las barras: no se muestran.
--]]--

local ButtonDialog = require("ui/widget/buttondialog")
local Device = require("device")
local Geom = require("ui/geometry")
local UIManager = require("ui/uimanager")
local Ajustes = require("bsh_ajustes_lectura")
local Dev = require("bsh_devocional")
local Devocionales = require("bsh_devocionales")
local UI = require("bsh_ui")
local Visor = require("bsh_k3_visor")
local Input = Device.input

local SOMBRA = 0.3 -- como el foco de los visores y de los ajustes avanzados
local AJUSTE_LECTURAS = "bsh_devocional_lecturas"

local K3 = {}

--- Foco con el D-Pad sobre self.filas_menu (las filas UI.FilaMenu que arma construir()).
local function conFoco(Clase)
    local construir, init = Clase.construir, Clase.init
    function Clase:init()
        self.foco = self.foco or 1
        init(self)
        if Device:hasKeys() then
            self.key_events.Close = { { Input.group.Back } }
            self.key_events.FocoArriba = { { "Up" }, { "Left" } }
            self.key_events.FocoAbajo = { { "Down" }, { "Right" } }
            self.key_events.Activar = { { "Press" } }
        end
    end
    function Clase:construir()
        construir(self)
        local filas = self.filas_menu or {}
        self.foco = math.max(1, math.min(self.foco or 1, #filas))
        for i, fila in ipairs(filas) do
            local pintar = fila.paintTo
            fila.paintTo = function(f, bb, x, y)
                pintar(f, bb, x, y)
                if i == self.foco and f.dimen then
                    bb:darkenRect(f.dimen.x, f.dimen.y, f.dimen.w, f.dimen.h, SOMBRA)
                end
            end
        end
    end
    function Clase:filaEnfocada()
        return self.filas_menu and self.filas_menu[self.foco]
    end
    --- Mueve el foco y refresca solo las dos filas que cambian.
    function Clase:moverFoco(delta)
        local filas = self.filas_menu or {}
        if #filas == 0 then return true end
        local antes = filas[self.foco]
        self.foco = (self.foco - 1 + delta) % #filas + 1
        local zona
        for _, f in ipairs({ antes, filas[self.foco] }) do
            if f and f.dimen then
                local d = Geom:new{ x = f.dimen.x, y = f.dimen.y, w = f.dimen.w, h = f.dimen.h }
                zona = zona and zona:combine(d) or d
            end
        end
        UIManager:setDirty(self, zona and function() return "ui", zona end or "ui")
        return true
    end
    function Clase:onFocoArriba() return self:moverFoco(-1) end
    function Clase:onFocoAbajo() return self:moverFoco(1) end
    function Clase:onActivar()
        local fila = self:filaEnfocada()
        if fila and fila.callback and not fila.deshabilitada then fila.callback() end
        return true
    end
    return Clase
end

--- Editor de una fuente ---------------------------------------------------------------------

K3.Editor = conFoco(Devocionales.Editor:extend{
    name = "bsh_k3_devocional_fuente",
    sin_cerrar = true,
})

--- Un día -----------------------------------------------------------------------------------

local Vista = Visor:extend{
    name = "bsh_k3_devocional",
    css = Dev.CSS,
    app = nil, lista = nil, biblia = nil,
    fuente = nil, feed = nil, dia = nil,
}

function Vista:iniciar()
    self:prepararHtml()
end

function Vista:prepararHtml()
    self.titulo = Devocionales.fechaCorta(self.dia and self.dia.fecha) .. " · " .. (self.fuente.nombre or "")
    self.html = Dev.html(self.dia, { lecturas = G_reader_settings:isTrue(AJUSTE_LECTURAS) })
end

--- Otro día (o el mismo con otros ajustes): se vuelve a armar desde la primera página.
function Vista:refresh()
    self:prepararHtml()
    self:rehacer()
end

-- elegir, pasar y descargar días: lo mismo que en el PW3 (usan refresh)
Vista.moverDia = Devocionales.Vista.moverDia
Vista.mostrarEntrada = Devocionales.Vista.mostrarEntrada
Vista.elegirDia = Devocionales.Vista.elegirDia

--- Solo las citas bíblicas: los demás enlaces (páginas web) no se pueden abrir aquí.
function Vista:enfocable(uri)
    return uri ~= nil and uri:match("^verso://") ~= nil
end

function Vista:irAlLector(libro, cap, verso)
    if self.app then self.app:irAVerso(libro, cap, verso) end
end

function Vista:activar(uri)
    if not uri then return end
    local libro, cap = uri:match("^verso://capitulo%-(%d+)%-(%d+)$")
    if libro then return self:irAlLector(tonumber(libro), tonumber(cap)) end
    UI.previaVerso{
        uri = uri,
        biblia = self.biblia,
        al_abrir = function(l, c, v) self:irAlLector(l, c, v) end,
    }
end

function Vista:menu()
    local dialogo
    local function opcion(texto, accion)
        return { { text = texto, callback = function()
            UIManager:close(dialogo)
            accion()
        end } }
    end
    local con_lecturas = G_reader_settings:isTrue(AJUSTE_LECTURAS)
    local botones = {}
    if self.feed then
        botones[#botones + 1] = opcion("Elegir otro día…", function() self:elegirDia() end)
        botones[#botones + 1] = opcion("Día anterior", function() self:moverDia(1) end)
        botones[#botones + 1] = opcion("Día siguiente", function() self:moverDia(-1) end)
        botones[#botones + 1] = opcion("Volver a descargar este día", function()
            local entrada = Devocionales.entrada(self.feed, self.dia and self.dia.clave)
            if entrada then self:mostrarEntrada(entrada, true) end
        end)
    end
    botones[#botones + 1] = opcion(con_lecturas and "Ocultar el texto de las lecturas" or "Mostrar el texto de las lecturas", function()
        G_reader_settings:saveSetting(AJUSTE_LECTURAS, not con_lecturas)
        self:refresh()
    end)
    botones[#botones + 1] = opcion("Ajustes de lectura…", function() self.app:abrirAjustes("modulos") end)
    botones[#botones + 1] = opcion("Volver a las fuentes", function() self:onCerrar() end)
    dialogo = ButtonDialog:new{ title = self.fuente.nombre, title_align = "center", buttons = botones }
    UIManager:show(dialogo)
end

--- Ajustes de lectura cambiados (App:ajustesCambiados): la misma página con la letra nueva.
function Vista:aplicarAjustes()
    self.ajustes = Ajustes.leer("modulos")
    self:rehacer(true)
end

--- Back: a la lista, que se pone al día («Hoy ✓»).
function Vista:onCerrar()
    UIManager:close(self)
    if self.lista then self.lista:rehacer() end
    return true
end

K3.Vista = Vista

--- Lista de fuentes ------------------------------------------------------------------------

local Pantalla = conFoco(Devocionales.Pantalla:extend{
    name = "bsh_k3_devocionales",
    sin_cerrar = true,
    ayuda = "Press abre el devocional de hoy de la fuente. Lo descargado se lee sin conexión. Back vuelve a la Biblia.",
    Editor = K3.Editor,
    app = nil,
})

function Pantalla:mostrar(fuente, feed, dia)
    UIManager:show(Vista:new{
        fuente = fuente, feed = feed, dia = dia, biblia = self.biblia, app = self.app, lista = self,
    })
end

K3.Pantalla = Pantalla

--- Abre la lista desde el panel de la Biblia.
function K3.mostrar(app)
    local l = app.lector
    UIManager:show(Pantalla:new{ app = app, biblia = l and l.db, plugin_path = app.path })
end

return K3
