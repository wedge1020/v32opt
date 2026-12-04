// relied.c: main keeps values in registers across calls of work(), whose own loop the promote passes give
// registers that work's input list does not name. v32opt must notice and rerun without work's list.
#define NI __attribute__((noinline))
int g[64];
NI int leaf( int i ) { return i * 3; }
NI int work( int n )
{
    int s = 0;
    for( int i = 0; i < n; i++ )
        s += g[ i ] + leaf( i );
    return s;
}
int out;
int main( void )
{
    int t = 0, u = 1;
    for( int i = 0; i < 64; i++ ) g[ i ] = i;
    for( int k = 0; k < 40; k++ )
    {
        t += work( k );
        u += t;
    }
    out = t + u;
    return 0;
}
