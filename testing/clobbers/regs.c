// regs.c: three loops that add up the same 64 numbers, for chapter 12. They differ only in
// what else happens in the function: nothing (sum), a call in the loop (sum_twice), or the
// address of the total leaving the function (escapes). main runs one of them per frame, in
// turn, so cycles.sh can tell their costs apart.
// Written so that the stock compiler (compile) and v32cc both build it (hence int[ 64 ] data).
#include "video.h"
#include "time.h"

int[ 64 ] data;
int total;
int phase;

// no calls at all: a leaf function
int sum( int n )
{
    int i;
    int s;
    s = 0;
    for( i = 0; i < n; i++ )
        s += data[ i ];
    return s;
}

int twice( int a )
{
    return a * 2;
}

// the same loop, with a call in it
int sum_twice( int n )
{
    int i;
    int s;
    s = 0;
    for( i = 0; i < n; i++ )
        s += twice( data[ i ] );
    return s;
}

void bump( int* p )
{
    *p += 1;
}

// the same loop as sum, and then the address of s goes to another function
int escapes( int n )
{
    int i;
    int s;
    s = 0;
    for( i = 0; i < n; i++ )
        s += data[ i ];
    bump( &s );
    return s;
}

void main( void )
{
    int i;
    for( i = 0; i < 64; i++ )
        data[ i ] = i;

    while( 1 )
    {
        if( phase == 1 )
            total = sum( 64 );
        if( phase == 2 )
            total = sum_twice( 64 );
        if( phase == 3 )
            total = escapes( 64 );
        phase = (phase + 1) % 4;
        end_frame();
    }
}
