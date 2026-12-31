// Glow, rays, lens flares and highlights that don't clip. STEP is one of the pictures drawn on the way, FINAL puts it all together
#if defined(SETTINGS)
#ifdef VERTEX
float4 main(float4 p : POSITION) : POSITION { return float4(0, 0, 0, 1); }
#else
float4 main() : COLOR { return 0; }
#endif
#elif defined(VERTEX)
struct Out { float4 p : POSITION; float2 uv : TEXCOORD0; };
Out main(float4 p : POSITION, float2 uv : TEXCOORD0) { Out o; o.p = float4(p.xyz, 1); o.uv = uv; return o; }
#else
sampler From : register(s0);
sampler Other : register(s1);
float4 a : register(c0); // size of a pixel of From, and how many it has
float4 b : register(c1);
float4 c : register(c2);
float4 d : register(c3);

float Most(float3 x) { return max(x.r, max(x.g, x.b)); }

#ifndef FINAL
#if STEP == 0
// Only what is bright, with a soft start. b: threshold, softness, the brightest a point may be, exposure
float3 Take(float2 uv)
{
	float3 x = max(tex2Dlod(From, float4(uv, 0, 0)).rgb, 0) * b.w;
	x *= min(1, b.z / max(Most(x), 1e-4));
	float m = Most(x), knee = b.x * b.y + 1e-4, soft = clamp(m - b.x + knee, 0, 2 * knee);
	return x * (max(soft * soft / (4 * knee), m - b.x) / max(m, 1e-4));
}
#else
float3 Take(float2 uv) { return tex2Dlod(From, float4(uv, 0, 0)).rgb; }
#endif

// Five overlapping squares. The first time a square counts less the brighter it is, so that single points don't flicker
float3 Smaller(float2 uv)
{
	float3 p[13]; int n = 0;
	for (int y = -2; y <= 2; y++)
		for (int x = -2; x <= 2; x++)
			if ((x + y) % 2 == 0) p[n++] = Take(uv + float2(x, y) * a.xy);
	// p: rows of 3, 2, 3, 2, 3
	float3 s[5] = { (p[3] + p[4] + p[8] + p[9]) / 4, (p[0] + p[1] + p[5] + p[6]) / 4, (p[1] + p[2] + p[6] + p[7]) / 4, (p[5] + p[6] + p[10] + p[11]) / 4, (p[6] + p[7] + p[11] + p[12]) / 4 }, sum = 0;
	float all = 0;
	for (int i = 0; i < 5; i++)
	{
		float w = i ? 0.125 : 0.5;
		#if STEP == 0
		w /= 1 + Most(s[i]) * c.x;
		#endif
		sum += s[i] * w; all += w;
	}
	return sum / all;
}

float3 Larger(sampler s, float2 uv, float2 r)
{
	float3 sum = 0;
	for (int y = -1; y <= 1; y++)
		for (int x = -1; x <= 1; x++)
			sum += tex2Dlod(s, float4(uv + float2(x, y) * r, 0, 0)).rgb * ((x ? 1 : 2) * (y ? 1 : 2) / 16.0);
	return sum;
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
	#if STEP == 0 || STEP == 1
	return float4(Smaller(uv), 1);
	#elif STEP == 2
	// what is wider so far (From) and this size (Other). b: how far to reach, c: how much of this size
	return float4(Larger(From, uv, b.xy) * d.rgb + tex2Dlod(Other, float4(uv, 0, 0)).rgb * c.rgb, 1);
	#elif STEP == 3
	// one way of a ray. b: the way of a step, c: what is left after a step, d: less than this gives none
	float3 sum = 0;
	for (int i = 0; i < 8; i++)
	{
		float2 at = uv + b.xy * i;
		float3 x = tex2Dlod(From, float4(at, 0, 0)).rgb * all(at == saturate(at));
		x *= saturate((Most(x) - d.x) / max(d.x, 0.05) + (d.x <= 0)) ;
		sum += x * pow(max(c.rgb, 1e-6), i);
	}
	return float4(sum * d.yzw, 1);
	#else
	// b: ghosts, how far apart, halo, its size. c: height by width, how far colours part
	float2 way = 0.5 - uv, ring = normalize(way * float2(1, c.x) + 1e-5) * float2(1, 1 / c.x) * b.w * 0.5;
	float3 sum = 0;
	for (int m = 0; m < 7; m++)
	{
		// from red to blue, each a little further on
		float part = m / 3.0 - 1;
		float3 colour = saturate(1 - abs(part - float3(-0.8, 0, 0.8)) * 1.1) / float3(1.53, 2.3, 1.53);
		for (int i = 0; i < 6; i++)
		{
			float k = (i - 1.6) * b.y * 0.55 + (i > 1 ? 0.35 : -0.35);
			float2 at = 0.5 + way * k * (1 + part * c.y * 0.07);
			float edge = saturate(1 - length(at - 0.5) * 1.7);
			sum += tex2Dlod(From, float4(at, 0, 0)).rgb * colour * edge * edge * b.x * 0.35 * (i % 2 ? 0.6 : 1) * (0.75 + 0.25 * cos(i * 2.1 + float3(0, 2, 4)));
		}
		float2 to = uv + ring * (1 + part * c.y * 0.12);
		sum += tex2Dlod(From, float4(to, 0, 0)).rgb * colour * saturate(1 - length((to - 0.5) * float2(1, c.x)) * 2.2) * b.z;
	}
	return float4(sum, 1);
	#endif
}

#else
sampler Glow : register(s2);
sampler Rays : register(s3);
sampler Flares : register(s4);
float4 e : register(c4);
float4 f : register(c5);
float4 g : register(c6);
float4 h : register(c7);  // AgX, blacks, power of the middle tones, contrast
float4 i_ : register(c8); // saturation, vibrance, grain, its size in pixels of the source
float4 j : register(c9);  // tint of the shadows, shape of the picture
float4 k : register(c10); // tint of the highlights, sharpness
float4 l : register(c11); // white balance
float4 m : register(c12); // fringing, distortion, dice of the frame
float4 n_ : register(c13); // how much of the table, from what it is asked to the middles of its texels
float4 o_ : register(c14); // where what it is asked begins
float4 p_ : register(c15); // one over how far that goes
sampler3D Table : register(s5);
// g.yz: how much larger the picture is than what is seen
// a.z: only the bloom, a.w: height. b: the glow. c: rays, c.w: dirt. d: size of a pixel of the glow, size of dirt, width by height
// e: exposure, how soon highlights roll off, film, how much they turn white. f: strength of flares, dice. g: vignette

float2 Dice(float2 p) { float3 q = frac(p.xyx * float3(0.1031, 0.103, 0.0973)); q += dot(q, q.yzx + 33.33); return frac((q.xx + q.yz) * q.zy); }
float Smooth(float2 p) { float2 i = floor(p), u = frac(p); u *= u * (3 - 2 * u); return lerp(lerp(Dice(i).x, Dice(i + float2(1, 0)).x, u.x), lerp(Dice(i + float2(0, 1)).x, Dice(i + 1).x, u.x), u.y); }

// Round specks out of focus, one in some of the squares
float Specks(float2 p)
{
	float2 i = floor(p), at = Dice(i + 7.3), size = Dice(i + 41.7);
	float r = lerp(0.06, 0.3, size.x * size.x), away = length(frac(p) - lerp(0.3, 0.7, at));
	return step(0.55, size.y) * smoothstep(r, r * 0.7, away) * lerp(0.6, 1, saturate(away / r)) * at.x;
}

float3 Roll(float3 x, float from) { return x > from ? from + (1 - from) * (1 - exp(-(x - from) / (1 - from))) : x; }

// The view Blender uses, by Troy Sobotka. The curve is the usual fit of it
float3 AgX(float3 x)
{
	x = float3(dot(x, float3(0.842479, 0.0784336, 0.0792237)), dot(x, float3(0.0423282, 0.8784686, 0.0791661)), dot(x, float3(0.0423757, 0.0784336, 0.879143)));
	x = saturate((log2(max(x, 1e-10)) + 12.47393) / 16.5);
	float3 q = x * x, r = q * q;
	x = 15.5 * r * q - 40.14 * r * x + 31.96 * r - 6.868 * q * x + 0.4298 * q + 0.1191 * x - 0.00232;
	x = float3(dot(x, float3(1.196879, -0.0980209, -0.0990297)), dot(x, float3(-0.0528969, 1.1519031, -0.0989612)), dot(x, float3(-0.0529716, -0.0980435, 1.1510737)));
	return pow(saturate(x), 2.2);
}

// Everything that is a matter of taste, on what the eye sees as even steps
float3 Grade(float3 x, float2 seen)
{
	x = pow(saturate(x), 1 / 2.2);
	x = h.y > 0 ? x * (1 - h.y * 0.2) + h.y * 0.2 : max(x + h.y * 0.15, 0) / (1 + h.y * 0.15);
	x = pow(x, h.z);
	x = x < 0.45 ? 0.45 * pow(x / 0.45, h.w) : 1 - 0.55 * pow((1 - x) / 0.55, h.w);
	float light = dot(x, float3(0.2126, 0.7152, 0.0722)), much = Most(x) - min(x.r, min(x.g, x.b));
	x = max(lerp(light, x, i_.x * (1 + i_.y * (1 - much))), 0);
	x *= lerp(j.rgb, k.rgb, smoothstep(0.1, 0.8, light));
	if (n_.x > 0) x = lerp(x, tex3Dlod(Table, float4(saturate((x - o_.xyz) * p_.xyz) * n_.y + n_.z, 0)).rgb, n_.x);
	if (i_.z > 0)
	{
		float2 at = (seen * float2(d.w * g.z / g.y, 1) * a.w / g.z) / i_.w + m.zw;
		x += (Smooth(at) + Smooth(at * 1.7 + 31) - 1) * i_.z * 0.22 * (0.25 + 3 * light * (1 - light));
	}
	return pow(saturate(x), 2.2);
}

float4 main(float2 uv : TEXCOORD0) : COLOR
{
	float2 middle = (uv - 0.5) * g.yz * float2(d.w * g.z / g.y, 1), bent;
	float r2 = dot(middle, middle);
	bent = (uv - 0.5) * (m.y > 0 ? (1 + 0.7 * m.y * r2) / (1 + 0.7 * m.y * 0.25 * (1 + pow(d.w * g.z / g.y, 2))) : 1 + 0.6 * m.y * r2);
	uv = bent + 0.5;
	float4 scene = tex2Dlod(From, float4(uv, 0, 0));
	float3 x = scene.rgb;
	if (m.x > 0)
	{
		x.r = tex2Dlod(From, float4(bent * (1 + 0.02 * m.x * r2) + 0.5, 0, 0)).r;
		x.b = tex2Dlod(From, float4(bent * (1 - 0.02 * m.x * r2) + 0.5, 0, 0)).b;
	}
	if (k.w > 0)
	{
		float3 n[4], low = x, high = x, mean = 0;
		for (int i = 0; i < 4; i++)
		{
			n[i] = tex2Dlod(From, float4(uv + float2(i < 2 ? i * 2 - 1 : 0, i < 2 ? 0 : i * 2 - 5) / float2(a.w * d.w, a.w), 0, 0)).rgb;
			low = min(low, n[i]); high = max(high, n[i]); mean += n[i] / 4;
		}
		x = clamp(x + (x - mean) * k.w, low * 0.8, high * 1.2);
	}
	float3 glow = 0;
	for (int i = 0; i < 4; i++) glow += tex2Dlod(Glow, float4(uv + (float2(i % 2, i / 2) - 0.5) * d.xy, 0, 0)).rgb / 4;
	glow = max(lerp(dot(glow, float3(0.2126, 0.7152, 0.0722)), glow, b.w), 0) * b.rgb + tex2Dlod(Rays, float4(uv, 0, 0)).rgb * c.rgb + tex2Dlod(Flares, float4(uv, 0, 0)).rgb * f.x;
	// specks and smears on the glass show where light falls on it
	float2 seen = (uv - 0.5) * g.yz, at = seen * float2(d.w, 1) / d.z + 50;
	if (c.w > 0)
		glow *= 1 + c.w * (Specks(at * 7) * 1.5 + Specks(at * 17 + 5) * 1.2 + Specks(at.yx * 39 + 9) + smoothstep(0.35, 0.9, Smooth(at * float2(2, 6) + Smooth(at * 5) * 2) * Smooth(at * 11 + 3) * 1.8) * 1.2);
	x = max(x, 0) * e.x * (1 - a.z) + glow;
	x *= l.rgb;
	float2 off = seen * float2(d.w, 1); x *= 1 / pow(1 + g.x * dot(off, off), 2);
	x = lerp(x, saturate(x * 1.32 * (2.51 * x * 1.32 + 0.03) / (x * 1.32 * (2.43 * x * 1.32 + 0.59) + 0.14)), e.z);
	if (h.x > 0) x = lerp(x, AgX(x), h.x);
	[branch] if (e.y * (1 - h.x) > 0.002)
	{
		float most = Most(x), from = 1 - 0.85 * e.y, top = Roll(most, from).x;
		float3 kept = x * (top / max(most, 1e-4)), each = Roll(x, from);
		x = lerp(lerp(kept, each, 0.5), top, e.w * saturate((most - from) * 0.25));
	}
	[branch] if (any(abs(float4(h.yzw, i_.x) - float4(0, 1, 1, 1)) > 0.001) || i_.y || i_.z || n_.x > 0 || any(abs(j.rgb - k.rgb) + abs(j.rgb - 1) > 0.001)) x = Grade(x, seen);
	if (j.w > 0.5) x *= all(abs(middle) < 0.5 * float2(min(j.w, d.w * g.z / g.y), min(1, d.w * g.z / g.y / j.w)));
	// a little noise, or large glows show steps
	#if GAMMA
	x = saturate(x);
	#endif
	x += (frac(52.9829189 * frac(dot(uv * a.w * float2(d.w, 1) + f.yz, float2(0.06711056, 0.00583715)))) - 0.5) / 255 * 2.2 * pow(saturate(x) + 1e-4, 0.55);
	#if GAMMA
	x = x <= 0.0031308 ? x * 12.92 : 1.055 * pow(max(x, 1e-5), 1 / 2.4) - 0.055;
	#endif
	return float4(x, scene.a);
}
#endif
#endif
