/* What a checked language's output looks like (v32cs -O2): array checks that end in a noreturn call, calls through
 * function pointers, and a switch with a jump table, around loops worth registers.
 *     v32cc --hosted -O1 stackargs.c -o stackargs.asm */
#include <setjmp.h>

struct arr { int length; int data[12]; };
struct arr a = { 12, { 5, 3, 9, 1, 12, 7, 2, 8, 11, 4, 10, 6 } };
jmp_buf top;
int failed;
__attribute__((address(0x1000))) int result[16];      /* 12 sorted numbers, sum(), the index that failed, a marker */

__attribute__((noreturn, cold)) void fail(int i) { failed = i; longjmp(top, 1); }

#define AT(p, n) (*({ struct arr *p_ = (p); int i_ = (n); if ((unsigned)i_ >= (unsigned)p_->length) fail(i_); &p_->data[i_]; }))

/* the loop calls nothing but fail(): its variables go to registers */
void sort(struct arr *p)
{
    int i, j;
    for (i = 1; i < p->length; i++) {
        int v = AT(p, i);
        for (j = i; j > 0 && AT(p, j - 1) > v; j--)
            AT(p, j) = AT(p, j - 1);
        AT(p, j) = v;
    }
}

int twice(int x) { return 2 * x; }
int plus3(int x) { return x + 3; }
int (*ops[2])(int) = { twice, plus3 };

int step(int op, int x)
{
    switch (op) {
    case 0: return x + 1;
    case 1: return x * 3;
    case 2: return ops[0](x);
    case 3: return ops[1](x);
    case 4: return x - 7;
    case 5: return x ^ 5;
    default: return x;
    }
}

/* after the loop the walk of the registers meets step(): a jump table and calls through a register */
int sum(struct arr *p, int n)
{
    int i, s = 0;
    for (i = 0; i < n; i++)
        s += AT(p, i) * (i + 1);
    for (i = 0; i < 8; i++)
        s = step(i, s) % 10007;
    return s;
}

int main(void)
{
    int i;
    if (!setjmp(top)) {
        sort(&a);
        for (i = 0; i < a.length; i++)
            result[i] = a.data[i];
        result[12] = sum(&a, 12);
        result[14] = sum(&a, 13);       /* fails */
    } else
        result[13] = failed;
    result[15] = 99;
    return 0;
}
