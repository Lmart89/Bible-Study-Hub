--[[--
Devocionales desde un feed (RSS de WordPress) para leerlos en la app con su propio estilo. Solo
analiza y limpia texto: no descarga ni dibuja (eso lo hace la pantalla, con el http de KOReader).

Pensado para «Leyendo la Biblia» de Coalición por el Evangelio
(https://www.coalicionporelevangelio.org/leyendo-la-biblia/feed/), pero sirve para otros feeds:

    Dev.leerFeed(xml)       → { titulo, entradas = { { titulo, enlace, fecha, clave, contenido, resumen } } }
    Dev.leerPagina(html)    → { secciones = { { tipo = "devocional"|"lectura", titulo, html } },
                                anterior, siguiente }   (la página de un día, con sus pestañas)
    Dev.limpiar(html, o)    → HTML sencillo para la app (ver abajo)
    Dev.dia(entrada, pagina) → { titulo, fecha, clave, lecturas, secciones } listo para mostrar
    Dev.html(dia, o)        → el HTML final del día, con los estilos de la app

Por qué un parser propio y no el plugin de noticias de KOReader:
  * El feed trae el texto completo (content:encoded) solo en algunos días; en los demás trae un
    resumen genérico. La página del día sí lo trae siempre, en pestañas: «Devocional» (una o dos
    meditaciones) y las lecturas bíblicas del plan de M'Cheyne.
  * Con «artículo completo», el plugin guarda casi toda la página: cabecera, redes, selector de
    fecha, las cinco pestañas seguidas, botones y pie, y sin hoja de estilos. Además la página trae
    estilos en línea pensados para la web: el número de capítulo a 34 pt, la poesía dentro de
    <pre> (letra de máquina de escribir) y el crédito a 16 pt.
  * Aquí se toma solo el contenido de cada pestaña, se dejan las etiquetas de texto (párrafos,
    títulos, negrita, cursiva, versículos, citas, listas) sin estilos en línea, y las citas bíblicas
    («Hebreos 12:18-24», y «(12:20)» dentro del devocional de Hebreos 12) pasan a enlaces verso://
    que la app abre en la Biblia del usuario.

Dev.limpiar(html, o): o.libro = libro de contexto para las citas sin libro «(8:13)»;
o.citas = false para no enlazar citas.
--]]--

local Libros = require("bsh_libros")

local Dev = {}

--- Texto ------------------------------------------------------------------------------

local ENTIDADES = { amp = "&", lt = "<", gt = ">", quot = '"', apos = "'", nbsp = "\194\160",
    hellip = "…", ndash = "–", mdash = "—", laquo = "«", raquo = "»", ldquo = "“", rdquo = "”",
    lsquo = "‘", rsquo = "’", iexcl = "¡", iquest = "¿" }

local function utf8(n)
    if n < 0x80 then return string.char(n) end
    if n < 0x800 then return string.char(0xC0 + math.floor(n / 64), 0x80 + n % 64) end
    if n < 0x10000 then
        return string.char(0xE0 + math.floor(n / 4096), 0x80 + math.floor(n / 64) % 64, 0x80 + n % 64)
    end
    return string.char(0xF0 + math.floor(n / 262144), 0x80 + math.floor(n / 4096) % 64,
        0x80 + math.floor(n / 64) % 64, 0x80 + n % 64)
end

--- Quita las entidades (&amp; &#8220; &#x201C; &nbsp;…).
function Dev.texto(s)
    return ((s or ""):gsub("&(#?)([xX]?)(%w+);", function(num, hex, v)
        if num == "" then return ENTIDADES[v] end
        local n = tonumber(v, hex ~= "" and 16 or 10)
        return n and utf8(n)
    end))
end

local function recortar(s)
    return ((s or ""):gsub("^%s+", ""):gsub("%s+$", ""))
end

--- Texto plano de un trozo de HTML (sin etiquetas ni entidades, espacios juntados).
function Dev.plano(html)
    return recortar(Dev.texto((html or ""):gsub("<[^>]*>", " ")):gsub("[%s\194\160]+", " "))
end

local function escapar(s)
    return (s:gsub("&", "&amp;"):gsub("<", "&lt;"):gsub(">", "&gt;"))
end

--- Feed -------------------------------------------------------------------------------

-- Contenido de <campo>…</campo> (o CDATA): el HTML tal cual en CDATA; si no, sin entidades.
local function campo(xml, nombre)
    local esc = nombre:gsub("%p", "%%%0")
    local v = xml:match("<" .. esc .. "[^>]*>(.-)</" .. esc .. ">")
    if not v then return nil end
    local cdata = v:match("^%s*<!%[CDATA%[(.-)%]%]>%s*$")
    if cdata then return cdata end
    return Dev.texto(recortar(v))
end

local MESES = { Jan = 1, Feb = 2, Mar = 3, Apr = 4, May = 5, Jun = 6, Jul = 7, Aug = 8, Sep = 9, Oct = 10, Nov = 11, Dec = 12 }
local NOMBRES_MES = { "enero", "febrero", "marzo", "abril", "mayo", "junio", "julio", "agosto", "septiembre",
    "octubre", "noviembre", "diciembre" }
local DIAS = { Mon = "lunes", Tue = "martes", Wed = "miércoles", Thu = "jueves", Fri = "viernes", Sat = "sábado", Sun = "domingo" }

--- «Tue, 17 Nov 2026 06:45:09 +0000» → { año, mes, dia, semana = "martes" }, o nil.
-- Atom usa fechas ISO («2026-11-17T00:00:00-06:00»), sin el día de la semana
local SEMANA = { "domingo", "lunes", "martes", "miércoles", "jueves", "viernes", "sábado" }
local function diaDeSemana(a, m, d) -- Zeller (Sakamoto): 0 = domingo
    local t = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 }
    if m < 3 then a = a - 1 end
    return (a + math.floor(a / 4) - math.floor(a / 100) + math.floor(a / 400) + t[m] + d) % 7
end

--- «Tue, 17 Nov 2026 06:45:09 +0000» (RSS) o «2026-11-17T00:00:00-06:00» (Atom)
-- → { año, mes, dia, semana = "martes" }, o nil.
function Dev.fecha(pub)
    local sem, d, m, a = (pub or ""):match("(%a+),%s*(%d+)%s+(%a+)%s+(%d+)")
    if d and MESES[m] then
        return { anio = tonumber(a), mes = MESES[m], dia = tonumber(d), semana = DIAS[sem] }
    end
    local ai, mi, di = (pub or ""):match("^%s*(%d%d%d%d)%-(%d%d)%-(%d%d)")
    if not ai then return nil end
    ai, mi, di = tonumber(ai), tonumber(mi), tonumber(di)
    if mi < 1 or mi > 12 or di < 1 or di > 31 then return nil end
    return { anio = ai, mes = mi, dia = di, semana = SEMANA[diaDeSemana(ai, mi, di) + 1] }
end

--- «martes 17 de noviembre de 2026»
function Dev.fechaTexto(f)
    if not f then return "" end
    return (f.semana and (f.semana .. " ") or "") .. f.dia .. " de " .. NOMBRES_MES[f.mes] .. " de " .. f.anio
end

--- Atom (<feed><entry>): el enlace está en <link href="…">, la fecha en <published> o <updated>
-- y el texto en <content> (completo) o <summary>.
local function leerAtom(xml)
    local cabecera = xml:match("<feed[^>]*>(.-)<entry[%s>]") or ""
    local feed = { titulo = Dev.plano(campo(cabecera, "title") or "") , entradas = {}, atom = true }
    if feed.titulo == "" then feed.titulo = "Devocionales" end
    for entrada in xml:gmatch("<entry[^>]*>(.-)</entry>") do
        local enlace
        for etiqueta in entrada:gmatch("<link[^>]*>") do
            local rel = etiqueta:match('rel="([^"]*)"')
            local href = etiqueta:match('href="([^"]*)"')
            if href and (not rel or rel == "alternate") then enlace = Dev.texto(href) break end
        end
        local f = Dev.fecha(campo(entrada, "published") or campo(entrada, "updated"))
        local contenido = campo(entrada, "content")
        feed.entradas[#feed.entradas + 1] = {
            titulo = Dev.plano(campo(entrada, "title") or ""),
            enlace = enlace or "",
            fecha = f,
            clave = f and string.format("%04d-%02d-%02d", f.anio, f.mes, f.dia) or nil,
            -- en Atom, <content> es el texto completo (no un resumen)
            contenido = contenido and Dev.plano(contenido) ~= "" and contenido or nil,
            completo = contenido ~= nil,
            resumen = campo(entrada, "summary"),
        }
    end
    if #feed.entradas == 0 then return nil, "el feed no tiene entradas" end
    return feed
end

--- RSS o Atom → { titulo, entradas }. Las entradas van en el orden del feed (la más reciente primero).
function Dev.leerFeed(xml)
    if xml and xml:find("<feed", 1, true) and xml:find("<entry", 1, true) and not xml:find("<rss", 1, true) then
        return leerAtom(xml)
    end
    if not xml or not xml:find("<rss", 1, true) and not xml:find("<item", 1, true) then
        return nil, "no es un feed RSS ni Atom"
    end
    local canal = xml:match("<channel>(.-)<item") or ""
    local feed = { titulo = campo(canal, "title") or "Devocionales", entradas = {} }
    for item in xml:gmatch("<item>(.-)</item>") do
        local f = Dev.fecha(campo(item, "pubDate"))
        local contenido = campo(item, "content:encoded")
        feed.entradas[#feed.entradas + 1] = {
            titulo = Dev.plano(campo(item, "title") or ""),
            enlace = recortar(campo(item, "link") or ""),
            fecha = f,
            clave = f and string.format("%04d-%02d-%02d", f.anio, f.mes, f.dia) or nil,
            -- vacío o muy corto = el feed no trajo el texto de ese día: hay que ir a la página
            contenido = contenido and #Dev.plano(contenido) > 400 and contenido or nil,
            resumen = campo(item, "description"),
        }
    end
    if #feed.entradas == 0 then return nil, "el feed no tiene entradas" end
    return feed
end

--- Página del día ----------------------------------------------------------------------

--- La página de «Leyendo la Biblia»: cada pestaña tiene un <h2> («Devocional: Hebreos 12» o
-- «Hebreos 12») y su texto en <div class="row tab_body"> hasta <div class="row body_nav">.
-- Si no tiene pestañas, se busca el artículo de WordPress (entry-content o <article>).
function Dev.leerPagina(html)
    if not html then return nil, "página vacía" end
    local pagina = { secciones = {} }
    pagina.anterior = html:match('href="([^"]+)"%s+class="datepicker_prev"')
    pagina.siguiente = html:match('href="([^"]+)"%s+class="datepicker_next"')
    local pestanas = html:match('<div class="tab%-content">(.*)')
    if pestanas then
        local pos = 1
        while true do
            local i, j, titulo = pestanas:find("<h2[^>]*>(.-)</h2>", pos)
            if not i then break end
            local ini = pestanas:find('<div class="row tab_body">', j, true)
            local fin = ini and pestanas:find('<div class="row body_nav', ini, true)
            if not ini or not fin then break end
            local cuerpo = pestanas:sub(ini, fin - 1)
            titulo = Dev.plano(titulo)
            local devocional = titulo:match("^[Dd]evocional%s*:%s*(.+)$")
            pagina.secciones[#pagina.secciones + 1] = {
                tipo = devocional and "devocional" or "lectura",
                titulo = devocional or titulo,
                html = cuerpo,
            }
            pos = fin
        end
    end
    if #pagina.secciones == 0 then
        local cuerpo = html:match('<div[^>]-class="[^"]*entry%-content[^"]*"[^>]*>(.-)</article>')
            or html:match("<article[^>]*>(.-)</article>")
        if cuerpo then
            pagina.secciones[1] = { tipo = "devocional", titulo = Dev.plano(html:match("<h1[^>]*>(.-)</h1>") or ""), html = cuerpo }
        end
    end
    if #pagina.secciones == 0 then return nil, "no se encontró el texto del devocional" end
    return pagina
end

--- Limpieza ----------------------------------------------------------------------------

-- etiquetas que se quedan (con el nombre que usa la app); el resto se quita y queda su texto
local SE_QUEDAN = { p = "p", h1 = "h3", h2 = "h3", h3 = "h3", h4 = "h4", h5 = "h4", h6 = "h4", strong = "b", b = "b",
    em = "i", i = "i", u = "u", sup = "sup", blockquote = "blockquote", ul = "ul", ol = "ol", li = "li",
    br = "br", hr = "hr" }
-- etiquetas que se quitan con todo su contenido
local FUERA = { "script", "style", "noscript", "audio", "video", "iframe", "svg", "button", "form", "figure",
    "nav", "header", "footer", "select", "textarea" }

-- «Hebreos 12:18-24», «1 Co 13:4», «Juan 3.16»; también «Juan 3» no (sin versículo no se enlaza)
local REFERENCIA = "(%d?%s?[^%s%d%p<>][^%s%d%p<>]*)%s(%d+)[:%.](%d+)([%-–]?)(%d*)"

local function enlazarTexto(texto, libro_contexto)
    texto = texto:gsub(REFERENCIA, function(nombre, cap, verso, guion, hasta)
        local espacio, limpio = nombre:match("^(%s*)(.-)$")
        local libro = #limpio:gsub("^%d%s*", "") >= 2 and Libros.buscar(limpio)
        if not libro then return nil end
        local fin = (guion ~= "" and hasta ~= "") and ("-" .. hasta) or ""
        return string.format('%s<a href="verso://%d-%s-%s%s">%s %s:%s%s%s</a>', espacio, libro, cap, verso, fin,
            limpio, cap, verso, guion, hasta)
    end)
    if libro_contexto then
        -- «(12:20)», «(8:7-12)»: del libro que se está meditando
        texto = texto:gsub("%((%d+):(%d+)([%-–]?)(%d*)%)", function(cap, verso, guion, hasta)
            local fin = (guion ~= "" and hasta ~= "") and ("-" .. hasta) or ""
            return string.format('(<a href="verso://%d-%s-%s%s">%s:%s%s%s</a>)', libro_contexto, cap, verso, fin,
                cap, verso, guion, hasta)
        end)
    end
    return texto
end

--- Enlaza las citas solo en el texto, nunca dentro de una etiqueta.
local function enlazar(html, libro_contexto)
    local out, pos = {}, 1
    for ini, etiqueta, fin in html:gmatch("()(<[^>]*>)()") do
        out[#out + 1] = enlazarTexto(html:sub(pos, ini - 1), libro_contexto)
        out[#out + 1] = etiqueta
        pos = fin
    end
    out[#out + 1] = enlazarTexto(html:sub(pos), libro_contexto)
    return table.concat(out)
end

--- HTML de la web → HTML sencillo para la app: sin estilos en línea ni etiquetas de maquetación.
function Dev.limpiar(html, o)
    o = o or {}
    html = html or ""
    html = html:gsub("<!%-%-.-%-%->", "")
    for _, t in ipairs(FUERA) do
        html = html:gsub("<" .. t .. "[%s>].-</" .. t .. ">", ""):gsub("<" .. t .. "[^>]*/>", "")
    end
    -- número de capítulo (<strong><span style="font-size: 34pt;">12</span></strong>) → su propia clase
    html = html:gsub("<strong>%s*<span[^>]*font%-size:%s*%d%d+pt[^>]*>%s*(%d+)%s*</span>%s*</strong>", '<span class="cap">%1</span>')
    -- poesía: <pre><p style="padding-left…">línea\nlínea</p></pre> → párrafo con saltos de línea
    html = html:gsub("<pre[^>]*>(.-)</pre>", function(poema)
        poema = poema:gsub("<p[^>]*>", ""):gsub("</p>", "\n")
        local lineas = {}
        for l in (poema .. "\n"):gmatch("([^\n]*)\n") do
            if l:match("%S") then lineas[#lineas + 1] = recortar(l) end
        end
        return '<p class="poesia">' .. table.concat(lineas, "<br/>") .. "</p>"
    end)
    -- etiquetas: solo las de texto, sin atributos (salvo la clase propia y la sangría/alineación)
    html = html:gsub("<(/?)(%w+)([^>]*)>", function(cierre, nombre, attrs)
        nombre = nombre:lower()
        local nueva = SE_QUEDAN[nombre]
        if nombre == "span" and attrs:find('class="cap"', 1, true) then
            return cierre == "" and '<span class="cap">' or "</span>"
        end
        if nombre == "span" and cierre == "/" then return "" end
        if not nueva then return "" end
        if cierre == "/" then return "</" .. nueva .. ">" end
        if nueva == "br" or nueva == "hr" then return "<" .. nueva .. "/>" end
        if nueva == "p" then
            local clase = attrs:match('class="(poesia)"')
                or (attrs:match("padding%-left") and "sangria")
                or (attrs:match("text%-align:%s*center") and "centro")
            return clase and ('<p class="' .. clase .. '">') or "<p>"
        end
        return "<" .. nueva .. ">"
    end)
    -- el </span> del capítulo se perdió con los demás span: se vuelve a poner
    html = html:gsub('(<span class="cap">%d+)', "%1</span>")
    -- párrafos vacíos y «&nbsp;»; espacios de más
    html = html:gsub("&nbsp;", " "):gsub("\194\160", " ")
    html = html:gsub("<p[^>]*>%s*</p>", ""):gsub("<p[^>]*>%s*<br/>%s*</p>", "")
    html = html:gsub("<(%w+)>%s*</%1>", "")
    -- «The post … appeared first on …» de WordPress
    html = html:gsub("<p>The post .-appeared first on.-</p>", "")
    -- el crédito del libro («Usado con permiso») tras la raya, más pequeño
    html = html:gsub("<hr/>%s*<p>(.-)</p>", '<hr/><p class="credito">%1</p>')
    html = html:gsub("\n%s*\n+", "\n")
    if o.citas ~= false then html = enlazar(html, o.libro) end
    return recortar(html)
end

--- Día ---------------------------------------------------------------------------------

--- Las lecturas del título («1 Crónicas 9-10; Hebreos 12; …») con el libro y capítulo de cada una.
function Dev.lecturas(titulo)
    local lista = {}
    for parte in ((titulo or "") .. ";"):gmatch("([^;]+);") do
        parte = recortar(parte)
        local nombre, cap = parte:match("^(.-)%s+(%d+)")
        local libro = nombre and Libros.buscar(nombre)
        if not libro and parte ~= "" then libro = Libros.buscar(parte); cap = 1 end -- «Filemón»
        if parte ~= "" then lista[#lista + 1] = { texto = parte, libro = libro, cap = tonumber(cap) or 1 } end
    end
    -- un título que no nombra ningún libro («Selfish Love») no es una lista de lecturas
    for _, l in ipairs(lista) do
        if l.libro then return lista end
    end
    return {}
end

--- Une la entrada del feed con su página (si se descargó): las secciones ya limpias.
function Dev.dia(entrada, pagina)
    local dia = { titulo = entrada.titulo, fecha = entrada.fecha, clave = entrada.clave, enlace = entrada.enlace,
        lecturas = Dev.lecturas(entrada.titulo), secciones = {} }
    if pagina then
        -- la página puede traer sus propias lecturas (Nuestro Pan Diario: «La Biblia en un año»)
        if pagina.lecturas then
            dia.lecturas = Dev.lecturas(pagina.lecturas)
            dia.etiqueta_lecturas = pagina.etiqueta_lecturas
        end
        for _, s in ipairs(pagina.secciones) do
            local libro = Libros.referencia(s.contexto or s.titulo)
            dia.secciones[#dia.secciones + 1] = { tipo = s.tipo, titulo = s.titulo,
                html = Dev.limpiar(s.html, { libro = libro }) }
        end
    elseif entrada.contenido then
        dia.secciones[1] = { tipo = "devocional", titulo = "Devocional", html = Dev.limpiar(entrada.contenido) }
    end
    return dia
end

-- Estilos del devocional, para el HTML de la app (MuPDF). La letra, el interlineado y los márgenes
-- los añade la app con sus ajustes de lectura.
Dev.CSS = [[
@page { margin: 0; }
body { margin: 0; line-height: 1.45; text-align: justify; }
h1.dia { font-size: 1.25em; margin: 0 0 0.1em 0; text-align: left; }
p.fecha { margin: 0 0 0.6em 0; font-size: 0.85em; color: #444444; text-align: left; }
p.lecturas { margin: 0 0 1em 0; padding-bottom: 0.5em; border-bottom: 1px solid black; text-align: left; }
h2 { font-size: 1.12em; margin: 1.2em 0 0.5em 0; text-align: left; }
h2 span.tipo { font-weight: normal; font-size: 0.8em; color: #444444; }
h3 { font-size: 1em; margin: 1em 0 0.3em 0; text-align: left; }
h4 { font-size: 1em; font-style: italic; margin: 0.8em 0 0.3em 0; }
p { margin: 0 0 0.6em 0; }
p.poesia { text-align: left; margin-left: 1.5em; }
p.sangria { margin-left: 1.5em; }
p.centro { text-align: center; }
p.credito { font-size: 0.8em; color: #444444; text-align: left; }
span.cap { font-weight: bold; font-size: 1.6em; line-height: 1; margin-right: 0.15em; }
sup { font-size: 0.65em; font-weight: bold; }
blockquote { margin: 0.6em 0 0.6em 1.2em; font-style: italic; }
hr { border: 0; border-top: 1px solid #888888; margin: 1em 0; }
a { color: black; text-decoration: underline; }
a.lectura { font-weight: bold; }
]]

--- HTML final del día. o.lecturas = false oculta el texto bíblico de la página (solo enlaces a la Biblia).
function Dev.html(dia, o)
    o = o or {}
    local h = { '<h1 class="dia">' .. escapar(dia.titulo or "") .. "</h1>" }
    if dia.fecha then h[#h + 1] = '<p class="fecha">' .. escapar(Dev.fechaTexto(dia.fecha)) .. "</p>" end
    local enlaces = {}
    for _, l in ipairs(dia.lecturas or {}) do
        -- verso://capitulo-L-C: la pantalla abre ese capítulo en el lector
        enlaces[#enlaces + 1] = l.libro and string.format('<a class="lectura" href="verso://capitulo-%d-%d">%s</a>', l.libro, l.cap, escapar(l.texto))
            or escapar(l.texto)
    end
    if #enlaces > 0 then
        h[#h + 1] = '<p class="lecturas">' .. escapar(dia.etiqueta_lecturas or "Lecturas") .. ": "
            .. table.concat(enlaces, " · ") .. "</p>"
    end
    for _, s in ipairs(dia.secciones) do
        if s.tipo == "devocional" or o.lecturas ~= false then
            local tipo = s.tipo == "devocional" and "Devocional" or "Lectura"
            -- sin subtítulo si repite el título del día o no dice nada («Devocional»)
            local titulo = s.titulo or ""
            if not (#dia.secciones == 1 and s.tipo == "devocional"
                and (titulo == "" or titulo == "Devocional" or Dev.plano(titulo) == Dev.plano(dia.titulo or ""))) then
                h[#h + 1] = '<h2><span class="tipo">' .. tipo .. ":</span> " .. escapar(titulo) .. "</h2>"
            end
            h[#h + 1] = s.html
        end
    end
    if #dia.secciones == 0 then
        h[#h + 1] = "<p><i>El texto de este día no está descargado.</i></p>"
    end
    return table.concat(h, "\n")
end

return Dev
