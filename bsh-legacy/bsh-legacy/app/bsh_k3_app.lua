--[[--
Bible Study Hub, rama bsh-legacy (Kindle sin pantalla táctil: K3, K4…), sin el gestor de archivos
de KOReader. Desde la 2.0, bsh.sh y bsh_arranque abren la app sobre el KOReader instalado y llaman a
App:abrir() (en las 1.x lo hacía el reader.lua de su copia propia); al cerrarse la última pantalla,
UIManager termina y el lanzador devuelve el Kindle a su inicio.

Nombres de los módulos: bsh_* es el núcleo común con el PW3 (bsh_db, bsh_libros, bsh_notas…),
bsh_k3_* la capa propia del Kindle 3 y bsh_pw3_* la del PW3.

La app abre todas las pantallas desde aquí, para que Home (bsh_k3_teclas) sepa volver a la Biblia:
cierra lo que haya encima del lector, salvo una nota en edición, que antes pregunta (pedirSalida).
--]]--

local InputDialog = require("ui/widget/inputdialog")
local UIManager = require("ui/uimanager")
local logger = require("logger")
local Ajustes = require("bsh_ajustes_lectura")
local Libros = require("bsh_libros")
local Registro = require("bsh_registro")
local Teclas = require("bsh_k3_teclas")
-- K3 (con su copia de KOReader y música) o bsh-legacy (K4, K5…): ver bsh_edicion
local Edicion = require("bsh_edicion")

-- Desde la 2.0 (bsh_arranque, sobre el KOReader instalado): la app está en BSH_DIR y la carpeta
-- de trabajo es la de KOReader, así que su ruta va completa. En las 1.x (copia propia), «app» relativa.
local BSH_DIR = os.getenv("BSH_DIR")

local App = {
    path = BSH_DIR and (BSH_DIR .. "/app") or "app",
    lector = nil,
    -- la versión de KOReader con la que se probó; con otra, la app avisa una vez
    KOREADER_PROBADO = "v2026.07.1",
}

-- Iconos del panel: símbolos de la fuente de iconos de KOReader (nerdfonts/symbols.ttf), que los
-- botones usan como respaldo. Así cada opción sigue siendo un botón con foco para el D-Pad.
local ICONOS = {
    comentario = "\u{F075}", diccionario = "\u{F02D}", notas = "\u{F249}", nueva = "\u{F044}",
    estrella = "\u{F005}", copiar = "\u{F0C5}", pasaje = "\u{F0CA}", buscar = "\u{F002}",
    favoritos = "\u{F02E}", todas = "\u{F07C}", lectura = "\u{F036}", letra = "\u{F031}",
    engranaje = "\u{F013}", salir = "\u{F011}", devocional = "\u{F073}", musica = "\u{F001}",
    radio = "\u{F1EB}",
}

--- Pantalla de reposo: el logo con «Bible Study Hub» (app/suspension/suspension.svg, de
-- tools/suspension_k3.py) y, debajo, el recuadro «Kindle en suspensión» de KOReader. Son ajustes
-- de la configuración propia de la app (settings.reader.lua de su carpeta), no los de KOReader.
local REPOSO = {
    screensaver_type = "random_image", -- una imagen de screensaver_dir: la única que hay
    screensaver_img_background = "white",
    screensaver_stretch_images = false,
    screensaver_cycle_images_alphabetically = false,
    screensaver_show_message = true,
    screensaver_message = "Kindle en suspensión",
    screensaver_message_container = "box",
    screensaver_message_vertical_position = Edicion.reposo_posicion, -- % desde abajo: bajo el texto
    screensaver_message_alpha = 100,
}

function App:configurarReposo()
    local lfs = require("libs/libkoreader-lfs")
    for clave, valor in pairs(REPOSO) do G_reader_settings:saveSetting(clave, valor) end
    local app = self.path:sub(1, 1) == "/" and self.path or (lfs.currentdir() .. "/" .. self.path)
    G_reader_settings:saveSetting("screensaver_dir", app .. "/suspension")
end

--- Si el KOReader instalado no es el probado, lo dice una vez por versión (y abre
-- igual). Devuelve el texto del aviso o nil. (Igual que en la rama touch, bsh_pw3_app.)
function App.avisoVersion(actual, probado, ya_avisada)
    if not actual or actual == "" or actual:sub(1, #probado) == probado or ya_avisada == actual then return nil end
    return "Bible Study Hub se probó con KOReader " .. probado .. " y este Kindle tiene " .. actual
        .. ".\n\nLa app se abre igual. Si algo no funciona bien, instala KOReader " .. probado .. "."
end

function App:comprobarKOReader()
    if not BSH_DIR then return end
    local ok, Version = pcall(require, "version")
    local actual = ok and Version and Version.getCurrentRevision and Version:getCurrentRevision() or nil
    local texto = App.avisoVersion(actual, self.KOREADER_PROBADO, G_reader_settings:readSetting("bsh_aviso_koreader"))
    if not texto then return end
    G_reader_settings:saveSetting("bsh_aviso_koreader", actual)
    UIManager:show(require("ui/widget/infomessage"):new{ text = texto })
end

function App:abrir()
    -- antes que nada: que el montón de C no deje al JIT sin sitio para su código (bsh_k3_jit)
    pcall(function() require("bsh_k3_jit").preparar() end)
    -- de la 1.7 o anterior: datos, ajustes y módulos pasan a los nombres actuales (bsh_migracion)
    require("bsh_migracion").ejecutar{ limpiar_app = true }
    if Edicion.contraste_alto then require("bsh_ui").contrasteAlto() end
    -- legacy: la vista previa de versículos (búsqueda, comentarios, diccionarios, notas) como ficha
    if Edicion.previa_ficha then require("bsh_ui").vistaPrevia = require("bsh_k3_previa").abrir end
    self:configurarReposo()
    -- contraste del texto y tiempo antes del reposo (Ajustes avanzados → Ajustes de pantalla)
    require("bsh_dispositivo").iniciar()
    -- actualizaciones por Wi-Fi (módulo común con touch): nombre, paquetes <prefijo>-…tar y reinicio
    require("bsh_actualizar").configurar{ nombre = Edicion.nombre, prefijo = Edicion.prefijo,
        reiniciar = function() self:reiniciarKOReader() end }
    Teclas.activar{
        al_inicio = function() self:irAInicio() end,
        al_emergencia = function() self:emergencia() end,
        -- música: Alt + Espacio / F / M y las teclas de volumen (bsh_k3_musica); solo en el K3
        al_musica = Edicion.musica and function(accion) self:teclaMusica(accion) end or nil,
    }
    -- con música sonando, el reposo propio de la app no cuenta
    if Edicion.musica then
        require("bsh_dispositivo").ocupado = function() return require("bsh_k3_musica").ocupado() end
    end
    local Carga = require("bsh_carga")
    UIManager:show(Carga:new{
        plugin_path = self.path,
        al_terminar = function() self:abrirLector() end,
    })
end

function App:abrirLector()
    local Lector = require("bsh_k3_lector")
    self.lector = Lector:new{ plugin_path = self.path, app = self }
    UIManager:show(self.lector)
    self:comprobarKOReader()
end

--- El lector se cerró: la app termina (salvo al reiniciar) y la música se apaga.
function App:alCerrarLector()
    self.lector = nil
    if not self.reiniciando then
        Teclas.desactivar()
        self:cerrarMusica()
    end
end

--- Cierra el motor de música (si se llegó a usar).
function App:cerrarMusica()
    local cargada = package.loaded["bsh_k3_musica"]
    if cargada then pcall(cargada.cerrar) end
end

--- Home: cierra todo lo que haya encima de la Biblia.
function App:irAInicio()
    if not self.lector then return end
    local top = UIManager:getNthTopWidget()
    while top and top ~= self.lector do
        if top.pedirSalida then -- una nota en edición: pregunta y vuelve a intentarlo
            return top:pedirSalida(function() self:irAInicio() end)
        end
        UIManager:close(top)
        top = UIManager:getNthTopWidget()
    end
    UIManager:setDirty(self.lector, "flashui")
end

--- Back mantenido: sale sin preguntar. Solo guarda la posición y cierra las bases.
function App:emergencia()
    logger.warn("[BSH-K3] cierre de emergencia")
    Teclas.desactivar()
    self:cerrarMusica()
    if self.lector then pcall(self.lector.cerrarBases, self.lector) end
    UIManager:quit(0)
end

--- Reinicia la app entera (lo usa una actualización): guarda la posición, cierra las bases y sale
-- con el código 85, con el que koreader.sh vuelve a abrir reader.lua con los archivos nuevos.
function App:reiniciarKOReader()
    Teclas.desactivar()
    self:cerrarMusica()
    if self.lector then pcall(self.lector.cerrarBases, self.lector) end
    UIManager:restartKOReader()
end

--- «Reiniciar» (Ajustes avanzados, tras importar módulos o cambiar su carpeta): reinicio completo,
-- como tras una actualización. La app sale con el código 85 y el lanzador la abre en un proceso
-- nuevo, así que también se cargan los archivos de la app que hayan cambiado (antes solo volvía a
-- la pantalla de carga con el código ya cargado en memoria).
function App:reiniciar()
    Registro.olvidar()
    self.reiniciando = true
    self:reiniciarKOReader()
end

--- Abre un versículo en la Biblia, cerrando lo que haya encima (desde comentarios, notas…).
function App:irAVerso(libro, cap, verso)
    self:irAInicio()
    if self.lector then self.lector:irA(libro, cap, verso) end
end

--- Panel lateral ------------------------------------------------------------------------

function App:abrirPanel()
    local l = self.lector
    local c = l:conteoModulos()
    local ref = l:referencia()
    local notas = l.usuario and l.usuario:contarNotas(l.libro, l.cap, l.verso_sel) or 0
    local opciones = {}
    local function opcion(icono, texto, accion) opciones[#opciones + 1] = { ICONOS[icono] .. "   " .. texto, accion } end
    local simple = Edicion.panel_simple
    if simple then
        -- legacy (orden del usuario, 2026-11-30): nueva nota y todas las notas desde Notas (Menu),
        -- guardar en favoritos desde Favoritos (Menu), el tipo de letra dentro de Ajustes de lectura
        -- y, en lugar de «Salir», el pie «Para salir presione Back» (también en Ajustes avanzados)
        opcion("pasaje", "Ir a pasaje…", function() self:abrirSelector() end)
        opcion("buscar", "Buscar en la Biblia…", function() self:pedirBusqueda() end)
        opcion("comentario", "Comentario · " .. tostring(c.total_comentarios), function() self:abrirComentario() end)
        opcion("diccionario", "Diccionario · " .. #c.palabras, function() self:abrirDiccionario() end)
        opcion("notas", "Notas · " .. notas, function() self:abrirNotas("ref") end)
        opcion("devocional", "Devocional de hoy", function() self:abrirDevocionales() end)
        opcion("favoritos", "Favoritos", function() self:abrirFavoritos() end)
        opcion("lectura", "Ajustes de lectura…", function() self:abrirAjustes() end)
        opcion("engranaje", "Ajustes avanzados…", function() self:abrirConfig() end)
    else
        opcion("comentario", "Comentario · " .. tostring(c.total_comentarios), function() self:abrirComentario() end)
        opcion("diccionario", "Diccionario · " .. #c.palabras, function() self:abrirDiccionario() end)
        opcion("notas", "Notas · " .. notas, function() self:abrirNotas("ref") end)
        opcion("nueva", "Nueva nota en " .. ref, function() self:nuevaNota() end)
        if l.verso_sel then
            opcion("estrella", "Guardar en favoritos", function() self:guardarFavorito() end)
            opcion("copiar", "Copiar el versículo", function() l:copiar() end)
        end
        opcion("pasaje", "Ir a pasaje…", function() self:abrirSelector() end)
        opcion("buscar", "Buscar en la Biblia…", function() self:pedirBusqueda() end)
        opcion("favoritos", "Favoritos", function() self:abrirFavoritos() end)
        opcion("todas", "Todas las notas", function() self:abrirNotas("todas") end)
        opcion("devocional", "Devocional de hoy", function() self:abrirDevocionales() end)
        if Edicion.musica then -- el K3 tiene audio; K4 y K5 no
            opcion("musica", require("bsh_k3_musica").textoPanel(), function() self:abrirMusica() end)
            opcion("radio", require("bsh_k3_musica").textoRadio(), function() self:abrirRadio() end)
        end
        opcion("lectura", "Ajustes de lectura…", function() self:abrirAjustes() end)
        opcion("letra", "Tipo de letra…", function() self:abrirFuentes() end)
        opcion("engranaje", "Ajustes avanzados…", function() self:abrirConfig() end)
        opcion("salir", "Salir", function() l:onCerrar() end)
    end
    local Panel = require("bsh_k3_panel")
    UIManager:show(Panel:new{ titulo = "Para " .. ref, opciones = opciones, arriba = l.alto_barra,
        pie = simple and "Para salir presione Back" or nil },
        nil, nil, 0, l.alto_barra)
end

--- Pantallas -----------------------------------------------------------------------------

function App:abrirComentario()
    local l = self.lector
    local c = l:conteoModulos()
    local Comentario = require("bsh_k3_comentario")
    UIManager:show(Comentario:new{
        plugin_path = self.path, app = self, biblia = l.db,
        libro = l.libro, cap = l.cap, verso = l.verso_sel, lista = c.comentarios,
    })
end

function App:abrirDiccionario()
    local l = self.lector
    local c = l:conteoModulos()
    local Diccionario = require("bsh_k3_diccionario")
    UIManager:show(Diccionario:new{
        plugin_path = self.path, app = self, biblia = l.db,
        ref = l:referencia(), palabras = c.palabras, lista = c.diccionarios,
    })
end

--- filtro: «ref» (las notas del pasaje) o «todas».
function App:abrirNotas(filtro)
    local l = self.lector
    if not l.usuario then return end
    if Edicion.notas_pestanas then -- legacy: la lista con dos pestañas (pasaje y todas)
        return UIManager:show(require("bsh_k3_notas_lista"):new{
            app = self, usuario = l.usuario, biblia = l.db,
            libro = l.libro, capitulo = l.cap, verso = l.verso_sel,
            pestana = filtro == "todas" and "todas" or "pasaje",
        })
    end
    local Notas = require("bsh_k3_notas")
    UIManager:show(Notas:new{
        app = self, usuario = l.usuario, biblia = l.db,
        libro = l.libro, capitulo = l.cap, verso = l.verso_sel, filtro = filtro,
    })
end

function App:nuevaNota()
    local l = self.lector
    if not l.usuario then return end
    require("bsh_k3_notas").editar{
        app = self, usuario = l.usuario, biblia = l.db,
        libro = l.libro, capitulo = l.cap, verso = l.verso_sel,
        al_guardar = function() l:actualizarNotas() end,
    }
end

function App:guardarFavorito()
    local l = self.lector
    require("bsh_favoritos").dialogo{
        usuario = l.usuario, libro = l.libro, cap = l.cap, verso = l.verso_sel,
    }
end

function App:abrirFavoritos()
    local l = self.lector
    local Favoritos = require("bsh_k3_favoritos")
    UIManager:show(Favoritos:new{ app = self, usuario = l.usuario, db = l.db })
end

function App:abrirSelector()
    local l = self.lector
    if not l.db then return end
    local Selector = require("bsh_k3_selector")
    UIManager:show(Selector:new{
        db = l.db, libro = l.libro, cap = l.cap,
        al_elegir = function(libro, cap, verso) l:irA(libro, cap, verso) end,
    })
end

--- Búsqueda: dónde (Libros.GRUPOS) y cómo (DB.MODOS), como en el PW3 -----------------------

local AJUSTE_BUSQUEDA = "bsh_busqueda" -- { rango, desde, hasta, modo }; se recuerda

function App:busqueda()
    self._busqueda = self._busqueda or G_reader_settings:readSetting(AJUSTE_BUSQUEDA) or { rango = "toda", modo = "todas" }
    return self._busqueda
end

function App:guardarBusqueda()
    G_reader_settings:saveSetting(AJUSTE_BUSQUEDA, self:busqueda())
end

--- Nombre, primer y último libro de dónde se busca.
function App:rangoBusqueda()
    local b = self:busqueda()
    return Libros.rango(b.rango, self.lector and self.lector.libro, b.desde, b.hasta)
end

--- Cuadro de búsqueda: el texto y, debajo (D-Pad abajo desde el texto), «Dónde» y «Cómo». Al
-- cambiar una opción el cuadro vuelve con lo escrito. Enter busca.
function App:pedirBusqueda(actual)
    local l = self.lector
    if not l.db then return end
    local DB = require("bsh_db")
    local modo = DB.modo(self:busqueda().modo)
    local dialogo
    local function reabrir(elegir)
        local escrito = dialogo:getInputText()
        UIManager:close(dialogo)
        local volver = function() self:pedirBusqueda(escrito) end
        elegir(self, volver, volver)
    end
    dialogo = InputDialog:new{
        title = "Buscar en la Biblia",
        description = modo.ayuda .. "\nD-Pad abajo: dónde y cómo buscar.",
        input = actual or self.consulta or "",
        input_hint = "amor",
        buttons = {
            { { text = "Dónde: " .. (self:rangoBusqueda()) .. "  ▾", callback = function() reabrir(self.elegirRango) end } },
            { { text = "Cómo: " .. modo.nombre .. "  ▾", callback = function() reabrir(self.elegirModo) end } },
            {
                { text = "Cancelar", id = "close", callback = function() UIManager:close(dialogo) end },
                { text = "Buscar", is_enter_default = true, callback = function()
                    local texto = dialogo:getInputText():gsub("^%s+", ""):gsub("%s+$", "")
                    if texto == "" then return end
                    UIManager:close(dialogo)
                    self:abrirResultados(texto)
                end },
            },
        },
    }
    UIManager:show(dialogo)
    dialogo:onShowKeyboard()
end

function App:abrirResultados(texto)
    local l = self.lector
    self.consulta = texto
    local Busqueda = require("bsh_k3_busqueda")
    UIManager:show(Busqueda:new{ app = self, db = l.db, libro = l.libro, consulta = texto })
end

--- Lista de opciones con ✓ en la actual. opciones: { {texto, actual, al_tocar}, …, columnas = n }
local function elegirEn(titulo, opciones, al_cancelar)
    local ButtonDialog = require("ui/widget/buttondialog")
    local dialogo
    local filas, fila = {}, {}
    for _, o in ipairs(opciones) do
        fila[#fila + 1] = { text = (o.actual and "✓ " or "") .. o.texto, callback = function()
            UIManager:close(dialogo)
            o.al_tocar()
        end }
        if #fila == (opciones.columnas or 2) then
            filas[#filas + 1], fila = fila, {}
        end
    end
    if #fila > 0 then filas[#filas + 1] = fila end
    filas[#filas + 1] = { { text = "Cancelar", callback = function()
        UIManager:close(dialogo)
        if al_cancelar then al_cancelar() end
    end } }
    -- Back también cancela (y así vuelve el cuadro de búsqueda con lo escrito)
    dialogo = ButtonDialog:new{ title = titulo, title_align = "center", buttons = filas, tap_close_callback = al_cancelar }
    UIManager:show(dialogo)
    return dialogo
end

--- Dónde buscar: grupos de libros, el libro actual o un tramo «desde … hasta …».
function App:elegirRango(al_elegir, al_cancelar)
    local b = self:busqueda()
    local libro = self.lector and self.lector.libro
    local opciones = {}
    for _, g in ipairs(Libros.GRUPOS) do
        local texto = g.nombre
        if g.id == "actual" then
            texto = "Libro actual: " .. Libros.nombre(libro)
        elseif g.id == "libros" and b.rango == "libros" then
            texto = (Libros.rango("libros", nil, b.desde, b.hasta)) .. "…"
        end
        opciones[#opciones + 1] = { texto = texto, actual = g.id == b.rango, al_tocar = function()
            if g.id == "libros" then return self:elegirLibros(al_elegir, al_cancelar) end
            b.rango = g.id
            self:guardarBusqueda()
            al_elegir()
        end }
    end
    elegirEn("Dónde buscar", opciones, al_cancelar)
end

--- Tramo de libros: primero desde cuál y luego hasta cuál (el mismo para buscar solo en uno).
function App:elegirLibros(al_elegir, al_cancelar)
    local Selector = require("bsh_k3_selector")
    UIManager:show(Selector:new{
        solo_libro = true,
        titulo = "Buscar desde el libro…",
        al_cancelar = al_cancelar,
        al_elegir = function(desde)
            UIManager:show(Selector:new{
                solo_libro = true,
                titulo = "…hasta el libro (" .. Libros.abreviatura(desde) .. " o uno posterior)",
                libro_min = desde,
                libro = desde,
                al_cancelar = al_cancelar,
                al_elegir = function(hasta)
                    local b = self:busqueda()
                    b.rango, b.desde, b.hasta = "libros", desde, hasta
                    self:guardarBusqueda()
                    al_elegir()
                end,
            })
        end,
    })
end

--- Cómo buscar: los modos, uno por fila; su explicación sale en el cuadro.
function App:elegirModo(al_elegir, al_cancelar)
    local DB = require("bsh_db")
    local b = self:busqueda()
    local opciones = { columnas = 1 }
    for _, m in ipairs(DB.MODOS) do
        opciones[#opciones + 1] = { texto = m.nombre, actual = m.id == b.modo, al_tocar = function()
            b.modo = m.id
            self:guardarBusqueda()
            al_elegir()
        end }
    end
    elegirEn("Cómo buscar", opciones, al_cancelar)
end

function App:abrirAjustes(seccion)
    if Edicion.ficha_lectura then -- legacy: la ficha flotante de filas iguales
        return require("bsh_k3_ficha_lectura").abrir{ seccion = seccion or "biblia", en = seccion or "biblia",
            al_cambiar = function(cambiada) self:ajustesCambiados(cambiada) end }
    end
    Ajustes.dialogo{ seccion = seccion or "biblia", en = seccion or "biblia", al_cambiar = function(cambiada)
        self:ajustesCambiados(cambiada)
    end, con_fuentes = Edicion.panel_simple } -- legacy: el tipo de letra va aquí, no en el panel
end

function App:abrirFuentes(seccion)
    Ajustes.dialogoFuentes{ seccion = seccion or "biblia", en = seccion or "biblia", al_cambiar = function(cambiada)
        self:ajustesCambiados(cambiada)
    end }
end

--- Rehace la pantalla que usa esos ajustes: la Biblia o, con «modulos», la que esté encima.
function App:ajustesCambiados(seccion)
    if seccion == "biblia" then
        if self.lector then self.lector:aplicarAjustes() end
        return
    end
    local top = UIManager:getNthTopWidget()
    local n = 1
    while top and top ~= self.lector do
        if top.aplicarAjustes then return top:aplicarAjustes() end
        n = n + 1
        top = UIManager:getNthTopWidget(n)
    end
end

--- Música --------------------------------------------------------------------------------

--- «Música» del panel y Alt + M: el reproductor si suena algo; si no, la lista de music/.
function App:abrirMusica()
    require("bsh_k3_reproductor").abrir(self, { musica_local = true })
end

--- «Radio por internet» del panel: la pantalla de la radio, sin pasar por el reproductor.
function App:abrirRadio()
    require("bsh_k3_reproductor").abrirRadio(self)
end

--- Teclas de la música en cualquier pantalla (bsh_k3_teclas): «alternar», «siguiente», «abrir»,
-- «subir» y «bajar» (volumen).
function App:teclaMusica(accion)
    local Musica = require("bsh_k3_musica")
    if accion == "alternar" then
        Musica.alternar()
    elseif accion == "siguiente" then
        if Musica.activa() then Musica.siguiente(true) end
    elseif accion == "abrir" then
        -- Alt + M: lo que suena (la radio si hay una emisora puesta; si no, la música)
        if self.lector then require("bsh_k3_reproductor").abrir(self) end
    elseif accion == "subir" or accion == "bajar" then
        local v = Musica.volumen((Musica.volumen()) + (accion == "subir" and 10 or -10))
        -- en el reproductor ya se ve en su píldora; en otra pantalla, un solo aviso al soltar la
        -- última pulsación (cada aviso obliga a pintar la pantalla de debajo, y en el K3 cuesta)
        local top = UIManager:getNthTopWidget()
        if top and top.name == "bsh_k3_reproductor" then return end
        if self.aviso_volumen then UIManager:unschedule(self.aviso_volumen) end
        self.aviso_volumen = function()
            self.aviso_volumen = nil
            local InfoMessage = require("ui/widget/infomessage")
            UIManager:show(InfoMessage:new{ text = "\u{F028}  Volumen " .. Musica.volumen() .. " %", timeout = 1 })
        end
        UIManager:scheduleIn(0.7, self.aviso_volumen)
        return v
    end
end

--- «Devocional de hoy»: las fuentes de devocionales (bsh_k3_devocionales).
function App:abrirDevocionales()
    require("bsh_k3_devocionales").mostrar(self)
end

function App:abrirConfig()
    require("bsh_k3_ajustes_avanzados").mostrar(self)
end

--- El contraste cambió: se vuelven a dibujar la Biblia y los visores abiertos (comentario,
-- notas…); los ajustes de encima se ven al volver.
function App:pantallaCambiada()
    local n = 1
    local w = UIManager:getNthTopWidget(n)
    while w do
        if w.html_widget and w.rehacer then w:rehacer(true) end
        n = n + 1
        w = UIManager:getNthTopWidget(n)
    end
end

--- Nombre corto de un pasaje, para títulos.
function App.ref(libro, cap, verso)
    return Libros.nombre(libro) .. " " .. cap .. (verso and (":" .. verso) or "")
end

return App
