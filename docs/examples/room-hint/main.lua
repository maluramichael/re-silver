-- Room hint: example mod for re-silver, Lua API 1 (docs/modding.md).
-- Shows the name of the room for three seconds after entering it and heals every hero a little after each victory.
-- F4 switches the hint on and off.

local HINT_TICKS = 90 -- the game runs at 30 ticks per second
local HEAL = 5        -- hit points per hero and victory

local enabled = true
local hint = ""
local hint_until = 0

engine.register_handler("on_room_enter", function(room)
  hint = "Entering " .. room
  hint_until = game.tick() + HINT_TICKS
end)

-- ui.text lasts until the next tick, so a text is drawn from on_tick for as long as it should stay.
engine.register_handler("on_tick", function(tick)
  if enabled and tick < hint_until then
    ui.text(70, 10, hint)
  end
end)

engine.register_handler("on_enemy_killed", function(id)
  local healed = 0
  for i = 1, hero.count() do
    healed = healed + hero.heal(i, HEAL)
  end
  if healed > 0 then
    engine.log("victory over " .. id .. ", the party healed " .. healed .. " hit points")
  end
end)

engine.register_handler("on_key", function(name)
  if name == "F4" then
    enabled = not enabled
  end
end)
