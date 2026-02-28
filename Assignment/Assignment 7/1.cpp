#include <iostream>
#include <cmath>

using namespace std;

int main()
{
    int a[]= {1805, 2150, 2296, 2800, 3681, 4965, 356, 544, 1212, 1523, 1618, 2069};
    int n= sizeof(a)/sizeof(int);
    int ans=0;
    for(int i=0;i<n-1;i++){
        ans+= abs(a[i] - a[i+1]);
    }

    cout << ans;

    return 0;
}