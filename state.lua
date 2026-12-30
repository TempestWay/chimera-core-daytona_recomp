-- Visible test. Leave the running bridge and the in-memory state available.
local start, loads=nil,0
local function mark(label)
    local _,tick,buttons,axis,video,audio,peak,polls=string.unpack("<I4I4I4i4I4I4I4I4",memory.read_bytes_as_binary_string(0,32,"Pad"))
    local tag=string.format("%s-f%d-t%d-v%d-a%d-p%d",label,emu.framecount(),tick,video,audio,polls)
    local v,ack,code,ready=string.unpack("<I4I4i4I4",comm.mmfRead("DaytonaChimera12Sync",16))
    local race=string.unpack("<I4",memory.read_bytes_as_binary_string(4,4,"Race"))
    tag=tag..string.format("-r%d-id%d-status%d",race,ack,code)
    console.log(tag)
    client.screenshot("@OUT@/"..tag..".png")
end
stateMark=function(label)
    if label=="02-before" then loads=loads+1 end
    if loads==2 then label=label=="02-before" and "06-before2" or "07-load2" end
    mark(label)
end
local function press(t,x) return t>=x and t<x+18 end
raceInput=function(i)
    local polls=string.unpack("<I4",memory.read_bytes_as_binary_string(28,4,"Pad"))
    if not start and polls>0 then start=i end
    local t=start and i-start or -1
    if t==1200 then mark("title") end
    if t==2400 then mark("menu") end
    if t==4681 then mark("04-next")
    elseif t==4686 then mark("settled1")
    elseif t==4926 then mark("settled2")
    elseif t==4740 then mark("05-second")
    elseif t==4921 then mark("08-next2")
    elseif t==4980 then mark("09-second2")
    elseif t==5160 then
        mark("10-handoff")
        if autoCloseState then client.exit() end
        raceInput=nil
        stateMark=nil
        console.log("Daytona: manual controls active. Enter = Start.")
    end
    return {Return=press(t,1080) or press(t,1320) or press(t,5070),
        J=t>=1560 and t<3540 and (t-1560)%240<18,
        W=(t>=3720 and t<4270) or (t>=4920 and t<5060),
        S=(t>=4270 and t<4660) or (t>=4680 and t<4910),
        F5=press(t,4200),F8=press(t,4680) or press(t,4920)}
end
