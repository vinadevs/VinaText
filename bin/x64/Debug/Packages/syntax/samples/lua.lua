-- Lua sample
local function greet(name)
  return "Hello, " .. (name or "World")
end
for i = 1, 3 do print(greet(i)) end
--[[ block comment ]]
