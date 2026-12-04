// loops.c: one function for each of -O3's passes, for chapter 13. main runs one of them per
// frame, in turn, with an idle frame between rounds, so cycles.sh can tell their costs apart.
#include "video.h"
#include "time.h"

#define N 64

int data[ N ];
int copy[ N ];
int table[ 16 ];
int count = N;                      // a bound the compiler cannot see through
int total;
int phase;

// a small function, called in a loop: inline
int twice( int x )
{
    return x * 2;
}

void brighten( void )
{
    int i;
    for( i = 0; i < N; i++ )
        copy[ i ] = twice( data[ i ] );
}

// sixteen rounds, known when compiling: loop-unroll, then peephole-repeat-imm
void clear16( void )
{
    int i;
    for( i = 0; i < 16; i++ )
        table[ i ] = 0;
}

// a constant bound too big to unroll, and an address that is only base + i: loop-index
int sum64( void )
{
    int i;
    int s = 0;
    for( i = 0; i < N; i++ )
        s += data[ i ];
    return s;
}

// a bound known only when running: loop-strength, loop-unroll-partial, loop-invert
int sum_n( int n )
{
    int i;
    int s = 0;
    for( i = 0; i < n; i++ )
        s += data[ i ] + i;
    return s;
}

void main( void )
{
    int i;
    for( i = 0; i < N; i++ )
        data[ i ] = i;

    while( 1 )
    {
        if( phase == 1 )
            brighten();
        if( phase == 2 )
            clear16();
        if( phase == 3 )
            total = sum64();
        if( phase == 4 )
            total = sum_n( count );
        phase = (phase + 1) % 5;
        end_frame();
    }
}
