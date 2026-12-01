--[[--
BSH-K3: protege la memoria de código del JIT de LuaJIT en el Kindle 3.

En el K3 todo se pinta en Lua (sin blitter en C), así que BSH depende de que LuaJIT compile los bucles
de dibujo. En ARM, LuaJIT solo puede poner su código compilado («mcode») a pocos MB del ejecutable
(los saltos de ARM no llegan más lejos), y el ejecutable luajit de KOReader está en 0x10000: justo
detrás empieza el montón de C (brk), que crece con el diccionario, sqlite, crengine… Cuando el montón
llena esa zona y LuaJIT necesita memoria nueva (al llenarse un área o tras vaciar sus trazas), ya no
encuentra sitio («failed to allocate mcode memory»): deja de compilar y cada pintado pasa de ~1 s a
~30 s, para siempre (visto en la 1.14 y la 1.16).

Remedio: al abrir BSH se pone una «valla» (64 KB sin permisos) poco por encima del final del montón. El
montón no puede crecer con brk más allá de una zona ocupada; glibc sigue entonces con mmap, que va a
direcciones altas. El hueco entre la valla y el límite del JIT queda libre para el código compilado.

También lleva la cuenta de las trazas abortadas y de los vaciados, para el registro.
]]

local logger = require("logger")

local M = {}

local ffi_ok, ffi = pcall(require, "ffi")
local cuenta = { ok = 0, abortadas = 0, vaciados = 0, motivos = {} }
local valla = nil       -- dirección de la valla (número), si se puso
local preparado = false

-- tamaño de lo que alcanza un salto del JIT en ARM: LJ_TARGET_JUMPRANGE 25 → ±(16 MB − 2 MB)
local ALCANCE = 14 * 1024 * 1024
local VALLA = 64 * 1024
local MARGEN = 1024 * 1024  -- lo que el montón aún puede crecer con brk antes de la valla

local function hex(n) return n and string.format("0x%x", n) or "?" end

--- Las zonas de memoria bajas (ejecutable, montón, código del JIT…) de /proc/self/maps.
-- Devuelve la lista {ini, fin, permisos, nombre} y el final del montón [heap].
local function zonasBajas(limite)
    local f = io.open("/proc/self/maps", "r")
    if not f then return {}, nil end
    local zonas, fin_heap = {}, nil
    for linea in f:lines() do
        local a, b, perm, resto = linea:match("^(%x+)%-(%x+)%s+(%S+)%s+%S+%s+%S+%s+%S+%s*(.*)$")
        if a then
            local ini, fin = tonumber(a, 16), tonumber(b, 16)
            if resto == "[heap]" then fin_heap = fin end
            if ini < limite then
                zonas[#zonas + 1] = { ini = ini, fin = fin, perm = perm, nombre = resto }
            end
        end
    end
    f:close()
    return zonas, fin_heap
end

--- Una línea con el mapa bajo de memoria, para el registro.
function M.mapa()
    local zonas, fin_heap = zonasBajas(0x02000000)
    local partes = {}
    for _, z in ipairs(zonas) do
        local nombre = z.nombre ~= "" and z.nombre:match("[^/]+$") or "anon"
        partes[#partes + 1] = string.format("%s-%s %s %s", hex(z.ini), hex(z.fin), z.perm, nombre)
    end
    return table.concat(partes, " | "), fin_heap
end

local function alEvento(que, _tr, _func, _pc, otr, oex)
    if que == "stop" then
        cuenta.ok = cuenta.ok + 1
    elseif que == "abort" then
        cuenta.abortadas = cuenta.abortadas + 1
        local m = cuenta.motivos
        local clave = tostring(otr)
        m[clave] = (m[clave] or 0) + 1
    elseif que == "flush" then
        cuenta.vaciados = cuenta.vaciados + 1
    end
end

--- Resumen de la actividad del JIT desde el último resumen (y lo pone a cero).
function M.resumen()
    local vmdef_ok, vmdef = pcall(require, "jit.vmdef")
    local motivos = {}
    for clave, n in pairs(cuenta.motivos) do
        local texto = clave
        local num = tonumber(clave)
        if vmdef_ok and vmdef.traceerr and num and vmdef.traceerr[num] then
            texto = vmdef.traceerr[num]:gsub("%%%a", "…")
        end
        motivos[#motivos + 1] = n .. "× " .. texto
    end
    table.sort(motivos)
    local activo = jit and jit.status() and "encendido" or "APAGADO"
    local s = string.format("JIT %s: %d trazas nuevas, %d abortadas%s, %d vaciados",
        activo, cuenta.ok, cuenta.abortadas,
        #motivos > 0 and (" (" .. table.concat(motivos, "; ") .. ")") or "", cuenta.vaciados)
    cuenta.ok, cuenta.abortadas, cuenta.vaciados, cuenta.motivos = 0, 0, 0, {}
    return s
end

--- Pone la valla sobre el montón y empieza a contar. Se llama una vez, al abrir BSH.
function M.preparar()
    if preparado or not jit or not ffi_ok then return end
    preparado = true
    -- código compilado: hasta 2 MB (por defecto 512 KB) y más trazas antes de vaciar todo; cada vaciado
    -- obliga a recompilar el pintado y a pedir memoria nueva, que es justo lo delicado aquí
    pcall(jit.opt.start, "maxmcode=2048", "maxtrace=2000")
    pcall(jit.attach, alEvento, "trace")

    local _, fin_heap = zonasBajas(0x02000000)
    if not fin_heap then
        logger.warn("[BSH-K3] JIT: sin [heap] en /proc/self/maps; no se pone valla")
        return
    end
    local limite = 0x10000 + ALCANCE
    local donde = math.floor((fin_heap + MARGEN) / 0x10000 + 1) * 0x10000
    if donde + VALLA + 1024 * 1024 > limite then
        logger.warn("[BSH-K3] JIT: el montón ya llega a", hex(fin_heap), "; no queda sitio para la valla")
        return
    end
    pcall(ffi.cdef, "void *mmap(void *addr, size_t len, int prot, int flags, int fd, long off);")
    pcall(ffi.cdef, "int munmap(void *addr, size_t len);")
    -- PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE (ARM Linux); la dirección es solo una pista
    local ok, p = pcall(function()
        return ffi.C.mmap(ffi.cast("void *", donde), VALLA, 0, 0x02 + 0x20 + 0x4000, -1, 0)
    end)
    if not ok then
        logger.warn("[BSH-K3] JIT: mmap falló:", tostring(p))
        return
    end
    local dir = tonumber(ffi.cast("uintptr_t", p))
    if dir == donde then
        valla = dir
        logger.info("[BSH-K3] JIT: valla en", hex(valla), "(montón hasta", hex(fin_heap) .. ")")
    else
        if dir ~= 0xffffffff then pcall(ffi.C.munmap, p, VALLA) end
        logger.warn("[BSH-K3] JIT: la valla no quedó en", hex(donde), "sino en", hex(dir), "; se quita")
    end
    logger.info("[BSH-K3] JIT: memoria baja:", (M.mapa()))
end

function M.valla() return valla end

return M
