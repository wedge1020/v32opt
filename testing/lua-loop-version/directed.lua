-- lua-loop-version directed cases: one function per case, results in r_* globals.
-- g and h are global tables; each loop reads them by index. Every loop is copied: the copy runs when g (and h)
-- hold tables at the loop's start, without their table checks; in --int its bounds test is made once, before it.
-- p01..p03, p07: plain copies (p02 two words, p03 a step of 2 and index i - 1, p07 a store into g's array)
-- p04: the limit is past the array part, p05: the start is 0 -- this run takes the original loop
-- p06: the loop stores to g, p08: a call in the loop changes g -- the copy leaves for the original there
-- p09: the index is not the counter (j = i + 1): the bounds test stays in the copy
r_p01 = 0 r_p02 = 0 r_p03 = 0 r_p04 = 0 r_p05 = 0 r_p06 = 0 r_p07 = 0 r_p08 = 0 r_p09 = 0
g = {} h = {}
for i = 1, 20 do g[i] = i * 3 h[i] = i + 100 end

function p01(n) local s = 0 for i = 1, n do s = s + g[i] end return s end
function p02(n) local s = 0 for i = 1, n do s = s + g[i] * h[i] end return s end
function p03(n) local s = 0 for i = 2, n, 2 do s = s + g[i] - h[i - 1] end return s end
function p04(n) local s = 0 for i = 1, n do local v = g[i] if v then s = s + v end end return s end
function p05(n) local s = 0 for i = 0, n do local v = g[i] if v then s = s + v else s = s + 1000 end end return s end
function p06(n) local s = 0 for i = 1, n do s = s + g[i] if i == 3 then g = h end end return s end
function p07(n) for i = 1, n do g[i] = g[i] + 1 end return g[n] end
function p08_swap() g, h = h, g end
function p08(n) local s = 0 for i = 1, n do s = s + g[i] if i == 2 then p08_swap() end end p08_swap() return s end
function p09(n) local s = 0 for i = 1, n do local j = i + 1 s = s + g[j] end return s end

function main()
  r_p01 = p01(20)
  r_p02 = p02(10)
  r_p03 = p03(16)
  r_p04 = p04(25)
  r_p05 = p05(6)
  r_p06 = p06(8)
  g = {} for i = 1, 20 do g[i] = i * 3 end
  r_p07 = p07(12) + g[1]
  r_p08 = p08(6)
  r_p09 = p09(15)
end
