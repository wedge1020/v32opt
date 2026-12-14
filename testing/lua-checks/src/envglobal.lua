local function upto10()
  local t = 0
  for i = 1, 10 do
    number_g = i + 1
    _ENV["number_g"] = "5"
    t = t + number_g
  end
  return t
end
function main()
  number_r2 = upto10()
end
