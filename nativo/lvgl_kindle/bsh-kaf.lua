--[[--
Ayudante de BSH-LVGL para el reposo del Kindle (firmware 5.x, PW3/PW4).

El lanzador para el framework (stop lab126_gui) para que cvm no repinte la biblioteca
encima de la app. Con el framework parado, powerd consulta «frameworkStarted» a
com.lab126.kaf, espera 10 s, cae en «Splash screen is on» e ignora el botón de
encendido y la propiedad powerButton... y el Kindle no se suspende.

Esto es lo mismo que hace KOReader en frameworkStopped() (device/kindle/device.lua):
se registra el publisher «com.lab126.kaf» con la propiedad entera frameworkStarted=1
y se descargan los blankets splash/screensaver. El proceso queda vivo (el handle de
lipc tiene que seguir abierto) hasta que el lanzador lo mata al salir.

Uso: /mnt/us/koreader/luajit bsh-kaf.lua
--]]--

package.cpath = "/usr/lib/lua/?.so;" .. package.cpath
local ok, lipc = pcall(require, "liblipclua")
if not ok then
    io.stderr:write("bsh-kaf: no está liblipclua\n")
    os.exit(1)
end
local h = lipc.init("com.lab126.kaf")
if not h then
    io.stderr:write("bsh-kaf: no se pudo abrir com.lab126.kaf\n")
    os.exit(1)
end
local p = h:register_int_property("frameworkStarted", "r")
if p then p.value = 1 end
pcall(function() h:set_string_property("com.lab126.blanket", "unload", "splash") end)
pcall(function() h:set_string_property("com.lab126.blanket", "unload", "screensaver") end)
io.stdout:write("bsh-kaf: frameworkStarted=1\n")
io.stdout:flush()

-- Dormir sin subprocesos (FFI a sleep de libc); al matar el proceso se acaba.
local ffi = require("ffi")
ffi.cdef[[unsigned int sleep(unsigned int seconds);]]
while true do ffi.C.sleep(3600) end
