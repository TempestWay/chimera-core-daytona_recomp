-- The 414da0c9 GUI starts a new project paused and in playback mode.
movie.setreadonly(false)
client.unpause()
local keyboard = {W="RT",S="LT",A="Left",D="Right",I="Up",K="Down",
                  J="A",L="B",U="X",O="Y",Q="LB",E="RB",Return="Start",Enter="Start",H="Back"}
local frame=0
while true do
    frame=frame+1
    local keys=raceInput and raceInput(frame) or input.get()
    local held={}
    for name,on in pairs(keys) do
        if on and keyboard[name] then held[keyboard[name]]=true end
    end
    joypad.set(held,1)
    comm.mmfCopyFromMemory("DaytonaChimera12Pad",0,32,"Pad")
    comm.mmfCopyToMemory("DaytonaChimera12AV",0,954436,"AV")
    emu.frameadvance()
end
