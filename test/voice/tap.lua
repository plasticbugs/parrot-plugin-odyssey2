-- SPDX-License-Identifier: MIT
-- test/voice/tap.lua -- MAME's Voice, for test/voice/compare.sh:
--   OUT    a folder: mame.log ("seconds attoseconds address data P1" for
--          each write that gets to The Voice) and mame.f32 (the speech
--          chip's samples, MAME's floats)
--   KEYS   the player: "frame:keys ...", as test/voice/host.c's SCRIPT
if _G.o2done then return end
_G.o2done = true
local dir = assert(os.getenv("OUT"))
local log = assert(io.open(dir .. "/mame.log", "w"))
local f32 = assert(io.open(dir .. "/mame.f32", "wb"))
local m = manager.machine
local cpu = m.devices[":maincpu"]
local dev
for t in pairs(m.devices) do if t:match(":speech$") then dev = t end end
_G.tap = cpu.spaces["io"]:install_write_tap(0x00, 0xff, "v", function(a, d, mask)
  local p1 = cpu.state["P1"].value
  if a >= 0x80 and (p1 & 0x50) == 0 then
    local t = m.time
    log:write(string.format("%d %d %02x %02x %02x\n", t.seconds, t.attoseconds, a, d, p1))
  end
end)
if dev then                      -- (the SP0256's stream, sample by sample)
  m.sounds[dev].hook = true
  emu.register_sound_update(function(st)
    local c = st[dev]; if not c then return end
    local b = c[1]; local n = #b
    for i = 1, n, 2000 do local j = math.min(i + 1999, n)
      f32:write(string.pack("<" .. string.rep("f", j - i + 1), table.unpack(b, i, j))) end
  end)
end
-- the script: "frame:keys ..." keys: names joined by +, held till the next entry
local ev = {}
for f, k in string.gmatch(os.getenv("KEYS") or "", "(%d+):(%S*)") do ev[#ev + 1] = { tonumber(f), k } end
local keyf, joyf = {}, {}
for tag, p in pairs(m.ioport.ports) do
  if tag:match("^:KEY%.%d$") then for n, f in pairs(p.fields) do keyf[n:match("^(%S+)") or n] = f end end
  if tag:match("^:JOY%.%d$") then for n, f in pairs(p.fields) do joyf[#joyf + 1] = { n, f } end end
end
local n, at = 0, 1
_G.fr = emu.add_machine_frame_notifier(function()
  n = n + 1
  while ev[at] and ev[at][1] <= n do
    local want = {}
    for k in ev[at][2]:gmatch("[^+]+") do want[k] = true end
    for name, f in pairs(keyf) do f:set_value(want[name] and 1 or 0) end
    for _, j in ipairs(joyf) do
      local on = (want.fire and j[1]:match("Button")) or (want.left and j[1]:match("Left")) or (want.right and j[1]:match("Right")) or (want.up and j[1]:match("Up")) or (want.down and j[1]:match("Down"))
      j[2]:set_value(on and 1 or 0)
    end
    at = at + 1
  end
end)
_G.st = emu.add_machine_stop_notifier(function() log:close(); f32:close() end)
