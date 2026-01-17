struct RandomPoint
{
    float x;
    float y;
    uint insideCircle;
    uint padding;
};

RWStructuredBuffer<RandomPoint> InputPoints : register(u0);
RWStructuredBuffer<uint> ResultBuffer : register(u1);

[numthreads(256, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint idx = DTid.x;
    
    float x = InputPoints[idx].x;
    float y = InputPoints[idx].y;
    
    float distSqr = x * x + y * y;
    uint inside = (distSqr <= 1.0f) ? 1 : 0;
    
    InputPoints[idx].insideCircle = inside;
    InterlockedAdd(ResultBuffer[0], inside);
}