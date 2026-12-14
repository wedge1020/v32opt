--#int
local function floop()
  local n = 0
  for x = 0.0, 1.0, 0.25 do n = n + 1 end
  return n
end
function main()
  number_r1 = floop()
end
