// Finds out how much the samples of a picture differ in every pixel, and smooths what is left of that, but no more
sampler Picture : register(s0);
sampler Front : register(s1);  // STEP 0: of this sample. After that: normals and distances of all samples so far
sampler Known : register(s2);  // mean and mean of the square of how bright it is
sampler Before : register(s3); // STEP 0: Front of the samples before
sampler First : register(s4);  // the picture before it was smoothed
float4 a : register(c0); // size of a pixel. STEP 0: share of this sample, single bright points. After that: step, last one
float4 b : register(c1); // how much, how many samples, size of a pixel at a distance of 1

// Even steps for the eye. What is brighter than white hardly counts
float Bright(float3 x) { float y = sqrt(max(dot(x, float3(0.2126, 0.7152, 0.0722)), 0)); return y < 0.8 ? y : 1.2 - 0.16 / (y - 0.4); }
float Plain(float3 x) { return sqrt(max(dot(x, float3(0.2126, 0.7152, 0.0722)), 0)); }
float4 At(sampler s, float2 uv, float2 o) { return tex2Dlod(s, float4(uv + o * a.xy, 0, 0)); }

#if STEP == 0
void main(float2 uv : TEXCOORD0, out float4 colour : COLOR0, out float4 front : COLOR1, out float4 known : COLOR2)
{
	colour = At(Picture, uv, 0);
	front = At(Front, uv, 0);
	front.a = front.a > 0 ? sqrt(front.a) : 1;
	[branch] if (a.w > 0)
	{
		// as bright as the second brightest next to it, times something
		float most = 0, second = 0;
		for (int i = 0; i < 8; i++)
		{
			float x = Plain(At(Picture, uv, float2((i + (i > 3)) % 3, (i + (i > 3)) / 3) - 1).rgb);
			if (x > most) { second = most; most = x; } else second = max(second, x);
		}
		float here = Plain(colour.rgb), limit = second * (1 + 3 * (1 - a.w) / a.w * 0.5) + 0.05;
		if (here > limit) colour.rgb *= limit * limit / (here * here);
	}
	float x = Bright(colour.rgb);
	known = float4(x, x * x, 0, 0);
	if (a.z < 0.999)
	{
		front = lerp(At(Before, uv, 0), front, a.z);
		known = lerp(At(Known, uv, 0), known, a.z);
	}
}
#elif STEP == 3
// Counts the pixels that are not good enough. b.x: how far off they may be
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	float sum = 0;
	for (int i = 0; i < 9; i++)
	{
		float2 k = At(Known, uv, float2(i % 3, i / 3) - 1).xy;
		sum += max(k.y - k.x * k.x, 0) / 9;
	}
	clip(sqrt(sum / pow(b.y, 1.5)) - b.x);
	return 0;
}
#elif STEP == 1
// How far off a pixel may be, in alpha
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	float3 x = At(Picture, uv, 0).rgb;
	float sum = 0, all = 0, mean = 0, square = 0;
	for (int i = 0; i < 9; i++)
	{
		float2 o = float2(i % 3, i / 3) - 1;
		float w = (o.x ? 1 : 2) * (o.y ? 1 : 2) / 16.0;
		float2 k = At(Known, uv, o).xy;
		sum += max(k.y - k.x * k.x, 0) * w;
		mean += k.x * w; square += k.x * k.x * w;
	}
	// few samples say little about how much they differ, but those next to each other do
	float apart = max(square - mean * mean, 0);
	return float4(x, (b.y < 3.5 ? max(sum, apart * 0.5) : sum) / pow(b.y, 1.5));
}
#else
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	float4 here = At(Picture, uv, 0), first = At(First, uv, 0), front = At(Front, uv, 0);
	float light = Bright(here.rgb), off = b.x * sqrt(here.a) * 2.5 + 1e-4, far = front.a * front.a, all = 0, left = 0;
	float3 sum = 0, n = front.xyz / max(length(front.xyz), 1e-3);
	float2 slope = float2(At(Front, uv, float2(1, 0)).a - At(Front, uv, float2(-1, 0)).a, At(Front, uv, float2(0, 1)).a - At(Front, uv, float2(0, -1)).a) / 2;
	for (int y = -2; y <= 2; y++)
		for (int x = -2; x <= 2; x++)
		{
			float2 o = float2(x, y) * a.z;
			float4 there = At(Picture, uv, o), way = At(Front, uv, o);
			float3 m = way.xyz / max(length(way.xyz), 1e-3);
			float w = (x == 0 ? 6 : abs(x) == 1 ? 4 : 1) * (y == 0 ? 6 : abs(y) == 1 ? 4 : 1);
			w *= exp(-abs(Bright(there.rgb) - light) / off - abs(way.a - front.a - dot(slope, o)) / (0.002 * front.a + 0.5 * dot(abs(slope), abs(o)) + 1e-5));
			w *= front.a >= 1 ? way.a >= 1 : pow(saturate(dot(m, n)), 24);
			if (x == 0 && y == 0) w = 36;
			sum += there.rgb * w; left += there.a * w * w; all += w;
		}
	return float4(sum / all, a.w ? first.a : left / (all * all));
}
#endif
