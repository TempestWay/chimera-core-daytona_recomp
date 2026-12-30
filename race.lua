-- Prepended by Play.ps1 only in an isolated race test. Use the regular input path.
local start=nil
local function pulse(t,x) return t>=x and t<x+0.30 end
local function testKeys(i)
    local polls=string.unpack("<I4",memory.read_bytes_as_binary_string(28,4,"Pad"))
    if not start and polls>0 then start=i end
    local t=start and (i-start)/60 or -1
    if t>=0 and (i-start)%300==0 then
        client.screenshot(string.format("@OUT@/race-%03d.png",math.floor(t)))
    end
    if t>=95 or i>=7500 then client.exit() end
    return {Return=pulse(t,18) or pulse(t,22),J=t>=26 and t<59 and ((t-26)%4)<0.30,
            W=t>=62 and t<88,A=pulse(t,75),D=pulse(t,79),S=t>=88 and t<93}
end
raceInput=testKeys
