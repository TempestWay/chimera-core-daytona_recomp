-- Visible test. Leave the running bridge and the in-memory state available.
local start, saved
local function mark(label)
    local _,tick,buttons,axis,video,audio,peak,polls=string.unpack("<I4I4I4i4I4I4I4I4",memory.read_bytes_as_binary_string(0,32,"Pad"))
    local tag=string.format("%s-f%d-t%d-v%d-a%d-p%d",label,emu.framecount(),tick,video,audio,polls)
    console.log(tag)
    client.screenshot("@OUT@/"..tag..".png")
end
local function press(t,x) return t>=x and t<x+18 end
raceInput=function(i)
    local polls=string.unpack("<I4",memory.read_bytes_as_binary_string(28,4,"Pad"))
    if not start and polls>0 then start=i end
    local t=start and i-start or -1
    if t==1200 then mark("title") end
    if t==2400 then mark("menu") end
    if t==4200 then
        saved=memorysavestate.savecorestate()
        daytonaState=saved
        mark("01-save")
    elseif t==4680 then
        mark("02-before")
        local ok,err=pcall(memorysavestate.loadcorestate,saved)
        if not ok then console.log(tostring(err)) end
        mark(ok and "03-load" or "03-error")
        movie.setreadonly(false)
        client.unpause()
    elseif t==4681 then mark("04-next")
    elseif t==4740 then mark("05-second")
    elseif t==4890 then
        mark("06-handoff")
        raceInput=nil
        console.log("Daytona: manual controls active. Enter = Start.")
    end
    return {Return=press(t,1080) or press(t,1320) or press(t,4810),
        J=t>=1560 and t<3540 and (t-1560)%240<18,
        W=t>=3720 and t<4270,S=t>=4270 and t<4660}
end
