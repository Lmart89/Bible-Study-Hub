--[[--
Textos del editor web de notas, en español y en inglés: los del Kindle, los del servidor y la
traducción de la página del editor web (bsh_notasweb_html, copia de la de BSH Text Editor 2, que
está en español).

    local T = require("bsh_notasweb_textos").para("en")   -- "es" o "en"
    T.cerrar_sesion
    Textos.traducirPagina(html, "en")

La página se traduce reemplazando cada texto con sus delimitadores (>texto<, 'texto' o "texto"),
para no tocar los datos de la nota: las marcas de alineación (<!--centro sangria:1-->) siguen en
español en el .md con cualquier idioma, como las escribe BSH Text Editor.
--]]--

local M = {}

local ES = {
    marca = "Notas web",
    -- pantalla del Kindle
    conectando_wifi = "Conectando al Wi-Fi…",
    iniciando = "Iniciando el servidor…",
    abre = "En el navegador del PC o del celular, en la misma red Wi-Fi, abre:",
    codigo = "Código para entrar",
    instrucciones = "Allí puedes ver, editar, crear e importar (Word) las notas de esta carpeta:",
    pausa = "Mientras la sesión está abierta, el Kindle espera aquí.",
    cerrar_tecla = "Back: cerrar la sesión",
    cerrar_boton = "Cerrar la sesión",
    pregunta_wifi = "El Wi-Fi está apagado o sin red.\n¿Encenderlo para editar las notas desde el navegador?",
    encender = "Encender",
    cancelar = "Cancelar",
    sin_wifi = "No se pudo encender el Wi-Fi.",
    sin_red = "No se pudo conectar a una red Wi-Fi.",
    sin_servidor = "No se pudo iniciar el servidor:\n",
    cerrada = "Sesión web cerrada.",
    cerrada_cambios = "Sesión web cerrada.\nNotas guardadas: %1",
    -- avisos de lo que pasa en el navegador
    conectado = "Conectado un navegador",
    guardada = "Guardada: «%1»",
    creada = "Nota nueva: «%1»",
    importado = "Documento de Word importado",
    navegador_cerro = "El navegador cerró la sesión",
    -- servidor
    entrar_pide = "Escribe el código que muestra el Kindle",
    entrar_mal = "Código incorrecto",
    entrar_boton = "Entrar",
    no_valida = "Petición no válida",
    no_existe = "No existe",
    no_existe_nota = "No existe la nota",
    falta_tam = "Falta el tamaño",
    muy_grande = "La nota es demasiado grande",
    incompleta = "No llegó la nota completa",
    no_guardo = "No se pudo guardar",
    guardado = "Guardado",
    no_creo = "No se pudo crear la nota",
    sesion_cerrada = "Sesión cerrada",
    docx_grande = "El documento es demasiado grande (máximo 20 MB)",
    docx_tmp = "No se pudo escribir el archivo temporal",
    docx_incompleto = "No llegó el documento completo",
    docx_mal = "No se pudo importar: ",
    docx_error = "error al leer el documento",
    error_kindle = "Error en el Kindle",
    termino = "La sesión web ya terminó",
    vacia = "La nota no puede quedar vacía",
    -- notas
    nota_libre = "Nota libre",
    nota = "Nota",
    fecha = "%d/%m/%Y %H:%M",
}

local EN = {
    marca = "Web Notes",
    conectando_wifi = "Connecting to Wi-Fi…",
    iniciando = "Starting the server…",
    abre = "In the browser of your computer or phone, on the same Wi-Fi network, open:",
    codigo = "Code to enter",
    instrucciones = "There you can view, edit, create and import (Word) the notes in this folder:",
    pausa = "While the session is open, the Kindle waits here.",
    cerrar_tecla = "Back: close the session",
    cerrar_boton = "Close the session",
    pregunta_wifi = "Wi-Fi is off or not connected.\nTurn it on to edit the notes from a browser?",
    encender = "Turn on",
    cancelar = "Cancel",
    sin_wifi = "Could not turn on Wi-Fi.",
    sin_red = "Could not connect to a Wi-Fi network.",
    sin_servidor = "Could not start the server:\n",
    cerrada = "Web session closed.",
    cerrada_cambios = "Web session closed.\nNotes saved: %1",
    conectado = "A browser connected",
    guardada = "Saved: “%1”",
    creada = "New note: “%1”",
    importado = "Word document imported",
    navegador_cerro = "The browser closed the session",
    entrar_pide = "Type the code shown on the Kindle",
    entrar_mal = "Wrong code",
    entrar_boton = "Enter",
    no_valida = "Invalid request",
    no_existe = "Not found",
    no_existe_nota = "The note does not exist",
    falta_tam = "Missing size",
    muy_grande = "The note is too big",
    incompleta = "The note did not arrive complete",
    no_guardo = "Could not save",
    guardado = "Saved",
    no_creo = "Could not create the note",
    sesion_cerrada = "Session closed",
    docx_grande = "The document is too big (20 MB at most)",
    docx_tmp = "Could not write the temporary file",
    docx_incompleto = "The document did not arrive complete",
    docx_mal = "Could not import: ",
    docx_error = "error reading the document",
    error_kindle = "Error on the Kindle",
    termino = "The web session has ended",
    vacia = "The note cannot be left empty",
    nota_libre = "Free note",
    nota = "Note",
    fecha = "%Y-%m-%d %H:%M",
}

M.ES, M.EN = ES, EN

--- Textos de un idioma ("es" o "en"; cualquier otro, inglés).
function M.para(idioma)
    return idioma == "es" and ES or EN
end

--- "es" si el idioma de KOReader es español; si no, "en".
function M.idiomaKOReader()
    local idioma = G_reader_settings and G_reader_settings:readSetting("language") or ""
    return tostring(idioma):match("^es") and "es" or "en"
end

--- %1 → valor.
function M.poner(texto, valor)
    return (texto:gsub("%%1", function() return tostring(valor) end))
end

-- Página: { texto exacto con sus delimitadores, traducción }. Cada uno debe aparecer en la
-- página (la prueba lo comprueba), para notar si la página de BSH Text Editor cambia.
M.PAGINA_EN = {
    { '<html lang="es">', '<html lang="en">' },
    { ">Cerrar sesión<", ">Close session<" },
    { "'Cerrar sesión'", "'Close session'" },
    { ">＋ Nueva nota<", ">＋ New note<" },
    { '"Menú"', '"Menu"' },
    { ">Importar documento de Word<", ">Import Word document<" },
    { "'Importar documento de Word'", "'Import Word document'" },
    { ">Cargando notas…<", ">Loading notes…<" },
    { "'Cargando notas…'", "'Loading notes…'" },
    { ">← Notas<", ">← Notes<" },
    { ">Nota<", ">Note<" },
    { "'Nota'", "'Note'" },
    { '"Nota"', '"Note"' },
    { ">Editar<", ">Edit<" },
    { "'Editar'", "'Edit'" },
    { '"Edición"', '"Editing"' },
    { '"Volver a la lista"', '"Back to the list"' },
    { '"Guardar"', '"Save"' },
    { "'Guardar'", "'Save'" },
    { '"Deshacer"', '"Undo"' },
    { '"Rehacer"', '"Redo"' },
    { '"Cortar"', '"Cut"' },
    { '"Copiar"', '"Copy"' },
    { '"Pegar"', '"Paste"' },
    { '"Negrita"', '"Bold"' },
    { '"Cursiva"', '"Italic"' },
    { '"Subrayado"', '"Underline"' },
    { '"Resaltar"', '"Highlight"' },
    { '"Formato"', '"Format"' },
    { ">Formato<", ">Format<" },
    { '"Cerrar sesión web y volver al Kindle"', '"Close the web session and go back to the Kindle"' },
    { '"Cerrar sesión web"', '"Close web session"' },
    { '"Cerrar formato"', '"Close format"' },
    { ">Texto<", ">Text<" },
    { ">Párrafo<", ">Paragraph<" },
    { ">Título<", ">Title<" },
    { ">Subtítulo<", ">Subtitle<" },
    { ">Título 2<", ">Heading 2<" },
    { ">Cita<", ">Quote<" },
    { ">Borrar formato<", ">Clear formatting<" },
    { '"Izquierda"', '"Left"' },
    { '"Centro"', '"Center"' },
    { '"Derecha"', '"Right"' },
    { '"Justificado"', '"Justified"' },
    { '"Reducir sangría"', '"Decrease indent"' },
    { '"Aumentar sangría"', '"Increase indent"' },
    { ">Interlineado<", ">Line spacing<" },
    { ">1,15<", ">1.15<" },
    { ">1,5<", ">1.5<" },
    { ">Conectando con el Kindle…<", ">Connecting to the Kindle…<" },
    { "'Sin cambios'", "'No changes'" },
    { "'La nota vacía no se guardó'", "'The empty note was not saved'" },
    { "'Guardado en el Kindle'", "'Saved on the Kindle'" },
    { "'No se pudo guardar: '", "'Could not save: '" },
    { "'Nota nueva sin guardar'", "'New note, not saved'" },
    { "'Cambios sin guardar'", "'Unsaved changes'" },
    { "'Nota sin título'", "'Untitled note'" },
    { "'Nombre de la nota'", "'Note name'" },
    { "'Así aparecerá en la lista de notas del Kindle.'", "'This is how it will appear in the Kindle note list.'" },
    { "'Cancelar'", "'Cancel'" },
    { "'Escribe un nombre para guardar la nota'", "'Type a name to save the note'" },
    { "'Esta nota todavía no está guardada en el Kindle.'", "'This note is not saved on the Kindle yet.'" },
    { "'Hay cambios desde la última vez que guardaste.'", "'There are changes since you last saved.'" },
    { "'Descartar cambios'", "'Discard changes'" },
    { "'Guardar y salir'", "'Save and leave'" },
    { "'Todavía no hay notas. Crea una nueva para comenzar.'", "'No notes yet. Create a new one to begin.'" },
    { "'Nota libre'", "'Free note'" },
    { "'Ver'", "'View'" },
    { "' nota(s) en el Kindle'", "' note(s) on the Kindle'" },
    { "'No se pudo cargar la lista de notas: '", "'Could not load the note list: '" },
    { "'Abriendo nota…'", "'Opening note…'" },
    { "'Nota sincronizada'", "'Note synced'" },
    { "'No se pudo abrir la nota: '", "'Could not open the note: '" },
    { "'Nueva nota'", "'New note'" },
    { "'Nota nueva'", "'New note'" },
    { "'No se pudo crear la nota: '", "'Could not create the note: '" },
    { "'Elige un archivo .docx. Los .doc antiguos hay que guardarlos antes como .docx en Word.'",
      "'Choose a .docx file. Save old .doc files as .docx in Word first.'" },
    { "'Entendido'", "'OK'" },
    { "'Guardar y continuar'", "'Save and continue'" },
    { "'Importando «'", "'Importing “'" },
    { "'»…'", "'”…'" },
    { "'Importado: '", "'Imported: '" },
    { "' imagen(es) omitida(s)'", "' image(s) left out'" },
    { "' tabla(s) como texto'", "' table(s) as text'" },
    { "'Importado de Word, sin guardar'", "'Imported from Word, not saved'" },
    { "'. Toca Guardar para ponerle nombre.'", "'. Tap Save to give it a name.'" },
    { "'No se pudo importar: '", "'Could not import: '" },
    { "'El navegador requiere usar su menú de portapapeles'", "'Use the browser clipboard menu instead'" },
    { "'Guardar y cerrar'", "'Save and close'" },
    { "'¿Cerrar la sesión web y volver a la edición local del Kindle?'",
      "'Close the web session and go back to the Kindle?'" },
    { "'Sesión cerrada'", "'Session closed'" },
    { "'No se pudo cerrar la sesión'", "'Could not close the session'" },
}

--- Reemplaza cada aparición exacta de a por b (sin patrones).
local function reemplazar(s, a, b)
    local partes, i = {}, 1
    while true do
        local j = s:find(a, i, true)
        if not j then break end
        partes[#partes + 1] = s:sub(i, j - 1)
        partes[#partes + 1] = b
        i = j + #a
    end
    partes[#partes + 1] = s:sub(i)
    return table.concat(partes)
end
M.reemplazar = reemplazar

--- La página del editor web en el idioma pedido, con la marca (nombre) en su título y cabecera.
function M.traducirPagina(html, idioma, marca)
    if marca then
        html = reemplazar(html, "<title>BSH Text Editor</title>", "<title>" .. marca .. "</title>")
        html = reemplazar(html, "<h1>BSH Text Editor</h1>", "<h1>" .. marca .. "</h1>")
    end
    if idioma ~= "es" then
        for _, par in ipairs(M.PAGINA_EN) do html = reemplazar(html, par[1], par[2]) end
    end
    return html
end

return M
