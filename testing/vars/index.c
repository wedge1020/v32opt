// index.c: a counter that loop-index folds an address into, and an inlined function that dce then removes.
int result;
int[ 16 ] hits;

int weight( int value )
{
    return value * 3 + 1;
}

int tally( int bonus )
{
    int total = bonus;
    for( int i = 0; i < 16; i++ )
    {
        total += weight( hits[ i ] );
    }
    return total;
}

void reset()
{
    for( int k = 0; k < 4; k++ )
        hits[ k ] = 0;
}

void main()
{
    reset();
    for( int n = 0; n < 16; n++ )
        hits[ n ] = n;
    result = tally( 100 );
}
