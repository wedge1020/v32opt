local function upto(n)
  local t = 0
  for i = 1, n do
    number_g = i + 1
    t = t + number_g
  end
  return t
end
local function upto10()
  local t = 0
  for i = 1, 10 do
    number_g = i + 1
    t = t + number_g
  end
  return t
end
function main()
  number_r1 = upto(10)
  number_r2 = upto10()
end
