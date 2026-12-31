-- The storm desk: a Lua mod for VCPDFR (ViceMenu's Lua). Put this folder in scripts\ beside ViceMenu.asi.
--
-- When a hurricane comes in, somebody at the county sits up all night with a phone and a map. This is them. They read the
-- weather out on your radio, send an ambulance when it gets bad, and pass on the calls nobody else will take.
--
-- A Lua mod can't walk into the station like a DLL does. It hears the wire, and it asks:
--   vh.on("vcpdfr.<what>", function(name, v) ... end)      what happened (docs/SDK.md has the list)
--   vh.emit("vcpdfr.ask.<what>", { ... })                  what you'd like done

local function ask(what, with) vh.emit("vcpdfr.ask." .. what, with or {}) end

local stage = "none"

local bulletins = {
  coming = {
    "County storm desk to all units. If you were going to buy water, that was yesterday.",
    "Storm desk. The bridges close when the wind says so, not when you're done.",
  },
  overhead = {
    "Storm desk to all units. Stay off the causeway. The causeway isn't staying on itself.",
    "Storm desk. Anything on the road now is either lost or looting.",
  },
  gone = {
    "Storm desk. It's past us. Mind the wires, every one of them is live until somebody says it isn't.",
  },
}

local function read_out()
  local list = bulletins[stage]
  if list then ask("say", {text = list[math.random(#list)]}) end
end

-- A call of our own, in the callouts.ini format. weight=0: dispatch never picks it, we offer it.
vh.on("vcpdfr.ready", function()
  ask("calls.add", {source = "Storm desk", ini = [[
[storm_desk_generator]
title=Somebody is walking off with a generator
details=A neighbour in {district} watched somebody carry a running generator out of a yard. The house went dark.
on_scene=Find whoever has the generator.
kind=single
comply=55
flee=40
fight=5
code=2
weight=0
event=arrive -> radio:The caller says you'll hear it before you see it.
event=stopped 60% -> say:It was running. I thought it was free.
]]})
end)

vh.on("vcpdfr.storm", function(_, v)
  stage = v.stage
  read_out()
  if stage == "overhead" then ask("units", {unit = "ems"}) end
end)

-- Your shift is over, and so is theirs.
vh.on("vcpdfr.shift.end", function() stage = "none" end)

vh.every(5 * 60 * 1000, function()
  if stage == "none" then return end
  if stage == "overhead" and math.random(2) == 1 then
    ask("calls.offer", {id = "storm_desk_generator"})
  else
    read_out()
  end
end)

vh.on("vcpdfr.call.refused", function(_, v)
  if v.id == "storm_desk_generator" then vh.log("storm desk: kept the call for later (" .. tostring(v.why) .. ")") end
end)

vh.on("vcpdfr.call.over", function(_, v)
  if v.id == "storm_desk_generator" then ask("card", {title = "Storm desk", lines = "The generator: " .. tostring(v.outcome) .. "\nThanks. We owe you a coffee."}) end
end)
