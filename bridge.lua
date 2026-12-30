-- Chimera 414da0c9. A quick slot lives in the current project session.
movie.setreadonly(false)
client.unpause()
local keyboard = {W="RT",S="LT",A="Left",D="Right",I="Up",K="Down",
                  J="A",L="B",U="X",O="Y",Q="LB",E="RB",Return="Start",Enter="Start",H="Back"}
local frame,last,loaded=0,0,false
local slot,course,previous=nil,0,{}
local function status()
    return string.unpack("<I4I4i4I4",comm.mmfRead("DaytonaChimera12Sync",16))
end
local function header()
    return string.unpack("<I4I4I4I4",memory.read_bytes_as_binary_string(0,16,"Race"))
end
local function message(s)
    console.log(s)
    gui.addmessage(s)
end
event.onloadstate(function() loaded=true end,"Daytona race restore")
local function quick(keys)
    local magic,target,_,generation=header()
    local _,_,_,ready=status()
    if keys.F5 and not previous.F5 then
        if magic~=0x44545331 or generation==0 or ready~=2 then
            message("Daytona: salve durante a corrida")
        else
            local ok,id=pcall(memorysavestate.savecorestate)
            if ok and id and id~="" then
                if slot then memorysavestate.removestate(slot) end
                slot,course=id,generation
                message("Daytona: estado salvo")
                if stateMark then stateMark("01-save") end
            else message("Daytona: falha ao salvar") end
        end
    elseif keys.F8 and not previous.F8 then
        if not slot or generation~=course or ready~=2 then
            message("Daytona: sem estado para esta corrida")
        else
            if stateMark then stateMark("02-before") end
            local ok,err=pcall(memorysavestate.loadcorestate,slot)
            if ok then
                loaded=true
                movie.setreadonly(false)
                client.unpause()
                if stateMark then stateMark("03-load") end
            else message("Daytona: "..tostring(err)) end
        end
    end
    previous={F5=keys.F5,F8=keys.F8}
end
local function exchange()
    local tick=string.unpack("<I4",memory.read_bytes_as_binary_string(4,4,"Pad"))
    comm.mmfCopyFromMemory("DaytonaChimera12Pad",0,32,"Pad")
    local restoring=loaded or tick<last
    last,loaded=tick,false
    local video,ack,code,ready=status()
    if restoring then
        local sig,target,_,generation=header()
        if sig==0x44545331 and generation~=0 and ready==2 then
            comm.mmfCopyFromMemory("DaytonaChimera12Load",0,73776,"Race")
            local request=ack+1
            comm.mmfWrite("DaytonaChimera12Request",string.pack("<I4",request))
            -- Wait for the frame thread's acknowledgement and its first NEW swap.
            for n=1,100000 do
                video,ack,code,ready=status()
                if ack==request and (code~=1 or video~=0) then break end
            end
            if ack==request and code==1 and video~=0 then
                message("Daytona: estado carregado")
            else message("Daytona: falha ao restaurar a corrida") end
        else message("Daytona: estado fora da corrida ativa") end
    end
    if ready==0 then
        comm.mmfCopyToMemory("DaytonaChimera12AV",0,954436,"AV")
        return
    end
    -- Never pair work RAM with another frame's pixels. On a racing write,
    -- retry the pair or retain the last intact one until the next update.
    for attempt=1,3 do
        local seq=status()
        if seq~=0 then
            local race=comm.mmfRead("DaytonaChimera12Race",73776)
            local av=comm.mmfRead("DaytonaChimera12AV",954436)
            if #race==73776 and #av==954436 and status()==seq and
               string.unpack("<I4",race,5)==seq and string.unpack("<I4",av)==seq and
               string.unpack("<I4",av,954433)==seq then
                memory.write_bytes_as_binary_string(0,race,"Race")
                memory.write_bytes_as_binary_string(0,av,"AV")
                return
            end
        end
    end
end
while true do
    frame=frame+1
    local keys=raceInput and raceInput(frame) or input.get()
    quick(keys)
    local held={}
    for name,on in pairs(keys) do
        if on and keyboard[name] then held[keyboard[name]]=true end
    end
    joypad.set(held,1)
    exchange()
    emu.frameadvance()
end
