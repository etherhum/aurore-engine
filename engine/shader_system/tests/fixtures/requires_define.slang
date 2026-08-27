#ifndef MY_FLAG
#error "MY_FLAG must be defined via -D"
#endif

[shader("compute")]
[numthreads(1, 1, 1)]
void main(uint3 tid : SV_DispatchThreadID) {}
