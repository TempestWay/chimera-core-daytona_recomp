-- Run in the Lua console of the 414da0c9 desktop application.
local function exchange()
    comm.mmfCopyFromMemory("DaytonaChimera12Pad", 0, 32, "Pad")
    comm.mmfCopyToMemory("DaytonaChimera12AV", 0, 954436, "AV")
end
while true do
    exchange()
    emu.frameadvance()
end
