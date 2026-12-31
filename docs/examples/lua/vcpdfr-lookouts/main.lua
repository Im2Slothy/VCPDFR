-- Lookouts: a Lua mod that writes calls while you play (docs/CALLOUTS.md). Put this folder in scripts\ beside ViceMenu.asi.
--
-- Now and then a witness remembers something about a car: what it was, what it did, and one detail nobody would make up. Each
-- call is put together from those, added to the board, offered once and taken off again.

local function one_of(list) return list[math.random(#list)] end
local function ask(what, with) vh.emit("vcpdfr.ask.calls." .. what, with) end

local cars = {"a white pickup", "a gold convertible", "a green minivan", "a silver coupe", "a black SUV", "an old brown station wagon"}

-- what they did, and what they're likely to do when they see you (out of a hundred)
local reasons = {
  {"left a gas station with the hose still in the tank", comply = 60, flee = 40, fight = 0},
  {"clipped a mailbox, a bicycle and another mailbox", comply = 45, flee = 50, fight = 5},
  {"drove off with somebody's jet ski and no lights", comply = 25, flee = 65, fight = 10},
  {"held up a bait shop and took the register, not the money", comply = 10, flee = 65, fight = 25, armed = 50, code = 3},
}

local details = {
  "There's a mattress on the roof, and it isn't tied down.",
  "The caller wrote the plate on a receipt, and lost the receipt.",
  "It has one hubcap. The caller was sure about the hubcap.",
  "The radio is loud enough that people two streets over called as well.",
}

local surprises = {
  "event=stopped 30% -> flee",
  "event=after:20 25% -> accomplice:flee",
  "event=stopped -> say:Is this about the mailbox?",
}

local count = 0
local function witness()
  count = count + 1
  local id, r = "lookout_" .. count, one_of(reasons)
  ask("add", {source = "Lookouts", ini = table.concat({
    "[" .. id .. "]",
    "title=Be on the lookout",
    "details=Look for " .. one_of(cars) .. " in {district}. It " .. r[1] .. ". " .. one_of(details),
    "kind=driver",
    "comply=" .. r.comply, "flee=" .. r.flee, "fight=" .. r.fight, "armed=" .. (r.armed or 0),
    "code=" .. (r.code or 2),
    "weight=0", -- only when we offer it
    one_of(surprises),
  }, "\n")})
  ask("offer", {id = id})
end

local function ours(v) return type(v.id) == "string" and v.id:sub(1, 8) == "lookout_" end

-- Taken, or not: each one is offered once.
vh.on("vcpdfr.call.over", function(_, v) if ours(v) then ask("remove", {id = v.id}) end end)
vh.on("vcpdfr.call.refused", function(_, v) if ours(v) then ask("remove", {id = v.id}) end end)

-- One witness every five minutes or so. Off duty or busy, VCPDFR says no, and that's fine.
vh.every(60 * 1000, function() if math.random(5) == 1 then witness() end end)
