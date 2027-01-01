// What mirrors, and how. SFM's own materials don't say how shiny they are, so the settings do. The rays that look for what is seen in it are in rays.hlsl
sampler Scene : register(s0);
sampler Front : register(s1);   // normals in the world, distance ahead
sampler Colours : register(s2); // of the textures alone
sampler Seen : register(s3);    // what rays found
sampler Mirrors : register(s5); // Luster's own materials: root of what they mirror straight ahead, and how rough they are
sampler Coats : register(s6);   // what lies over them: how much, how rough, what it mirrors straight ahead
sampler Ways : register(s4);    // where each pixel looks. w: how much it mirrors, and 2 for each 1/200 that it is darker
float4 across : register(c0);   // axes of the camera. w: what turns places on the screen into places
float4 up : register(c1);
float4 back : register(c2);
float4 lens : register(c3);     // middle of the screen, how far it sees
float4 eye : register(c4);      // where the camera is, seconds
float4 a : register(c5);        // strength, how much is mirrored straight ahead, roughness, a pixel across
float4 b : register(c6);        // only what faces up, follows the texture, a pixel down, only the reflections
float4 c : register(c7);        // puddles, their size, wet, ripples
float4 d : register(c8);        // dice, how flat floors are, whether to look at all
float4 e : register(c9);        // which of two layers

float4 At(float2 uv) { return tex2Dlod(Front, float4(uv, 0, 0)); }
float3 Place(float2 uv, float far) { return float3(((uv - 0.5) * float2(2, -2) + lens.xy) * float2(across.w, up.w) * far, -far); }
float2 OnScreen(float3 p) { return (p.xy / float2(across.w, up.w) / -p.z - lens.xy) * float2(0.5, -0.5) + 0.5; }
float3 Turn(float3 n) { return float3(dot(n, across.xyz), dot(n, up.xyz), dot(n, back.xyz)); }
float3 World(float3 p) { return across.xyz * p.x + up.xyz * p.y + back.xyz * p.z; }
float2 Dice(float2 at)
{
	float3 mix = frac(at.xyx * float3(0.1031, 0.1030, 0.0973));
	mix += dot(mix, mix.yzx + 33.33);
	return frac((mix.xx + mix.yz) * mix.zy);
}
float Rough(float2 x)
{
	float2 i = floor(x), f = x - i; f *= f * (3 - 2 * f);
	return lerp(lerp(Dice(i).x, Dice(i + float2(1, 0)).x, f.x), lerp(Dice(i + float2(0, 1)).x, Dice(i + 1).x, f.x), f.y);
}
// Rings of drops that fall into water
float2 Rings(float2 at, float size, float seed)
{
	float2 cell = floor(at / size), off = at / size - cell, r = Dice(cell + seed);
	float age = eye.w * 1.3 + r.x * 7;
	r = Dice(cell + seed + floor(age) * 3.7) * 0.5 + 0.25;
	age = frac(age);
	float2 way = off - r;
	float dist = length(way), ring = dist - age * 0.45;
	return way / max(dist, 1e-3) * sin(ring * 60) * exp(-ring * ring * 500) * (1 - age) * saturate(4 - 8 * max(abs(off.x - 0.5), abs(off.y - 0.5)));
}


// How much the material mirrors from here, for each colour, and how much what lies over it
void Shares(float4 own, float3 coat, float nv, float nc, out float3 base, out float over)
{
	float3 f = own.rgb * own.rgb; float rough = saturate((own.a - 0.1) / 0.9);
	over = coat.x * (coat.z + (1 - coat.z) * pow(1 - nc, 5) * (1 - coat.y * 0.6));
	base = (f + (max(1 - rough, f) - f) * pow(1 - nv, 5)) * (1 - over);
}
// Pixels next to each other look or don't look together, as a graphics card is only done when all of them are
const static float TOGETHER = 8;
float Most(float3 x) { return max(x.r, max(x.g, x.b)); }

#if STEP == 0
float4 main(float2 uv : TEXCOORD0, float2 at : VPOS) : COLOR
{
	float4 here = At(uv);
	float far = here.a * lens.z; float3 p = Place(uv, far);
	if (here.a <= 0) return 0;
	// Without the bumps. On each side it is taken from the neighbour that is less far away, so the outline of one thing is not the slope of another
	float2 h = float2(a.w, 0), g = float2(0, b.z);
	float l = At(uv - h).a, r0 = At(uv + h).a, t0 = At(uv - g).a, b0 = At(uv + g).a;
	float3 x = abs(l - here.a) < abs(r0 - here.a) ? p - Place(uv - h, l * lens.z) : Place(uv + h, r0 * lens.z) - p, y = abs(t0 - here.a) < abs(b0 - here.a) ? p - Place(uv - g, t0 * lens.z) : Place(uv + g, b0 * lens.z) - p;
	float3 flat = cross(x, y);
	flat *= dot(flat, p) > 0 ? -1 : 1;
	flat = normalize(flat);
	if (dot(flat, Turn(normalize(here.xyz))) < 0.3) flat = Turn(normalize(here.xyz)); // too thin to tell
	float rough = a.z, much = a.x, ahead = a.y, dark = 1;
	float3 world = normalize(here.xyz), on = World(p) + eye.xyz, even = World(flat);
	float level = smoothstep(0.6, 0.8, even.z);
	float4 look = tex2Dlod(Colours, float4(uv, 0, 0)); // a: 1 for the map
	// Shoulders and heads face up too, but a floor goes on to all sides. What stands in front of it doesn't count against it
	[branch] if (level > 0 && look.a < 0.5)
	{
		float3 side = normalize(cross(flat, float3(0.31, 0.95, 0.02)));
		float3 other = cross(flat, side);
		for (int i = 0; i < 4; i++)
		{
			float3 to = p + (i < 2 ? side : other) * (i % 2 ? 7 : -7);
			float2 place = OnScreen(to);
			float there = At(place).a * lens.z;
			if (to.z < -1 && max(abs(place.x - 0.5), abs(place.y - 0.5)) < 0.5 && (there <= 0 || there > -to.z + 1.5 - to.z * 0.006)) level = 0;
		}
	}
	float4 own = tex2Dlod(Mirrors, float4(uv, 0, 0)), layer = tex2Dlod(Coats, float4(uv, 0, 0));
	float3 coat = layer.rgb;
	bool ours = own.a > 0.05 && layer.a > 0.75;
	float bright = dot(look.rgb * look.rgb, float3(0.3, 0.6, 0.1));
	much *= lerp(1, level, b.x) * lerp(1, saturate(bright * 4 + 0.1), b.y);
	rough = saturate(rough + (0.5 - saturate(bright * 3)) * b.y * 0.3 * rough);
	// Water: everything level is damp, and puddles stand where the ground is low
	float damp = c.z * level, water = 0;
	[branch] if (c.x > 0 && level > 0)
	{
		float2 q = on.xy / c.y;
		float low = Rough(q) * 0.6 + Rough(q * 2.3 + 17) * 0.28 + Rough(q * 6.1 + 5) * 0.12, edge = 0.78 - c.x * 0.6;
		water = smoothstep(edge, edge + 0.05, low) * level;
		damp = max(damp, smoothstep(edge - 0.12, edge + 0.02, low) * level * 0.8);
	}
	rough = lerp(lerp(rough, min(rough, 0.35), damp), 0.02, water);
	much = max(much, max(damp * 0.6, water));
	ahead = max(ahead, 0.03 * damp + 0.05 * water);
	world = normalize(lerp(world, even, max(max(water, damp * 0.6), d.z * level)));
	dark = 1 - 0.45 * max(damp, water);
	[branch] if (c.w > 0 && water > 0)
	{
		float2 rings = Rings(on.xy, 14, 0) + Rings(on.yx + 5.3, 9, 31).yx;
		world = normalize(world + float3(rings * c.w * 0.25 * water, 0));
	}
	dark = floor((1 - dark) * 200) * 2;
	if (much < 0.004 && !ours) return float4(0, 0, 0, dark);

	// one way to look for every sample, spread out as much as it is rough
	float3 n = Turn(world), v = normalize(p);
	float2 r = frac(Dice(at) + d.xy);
	[branch] if (ours)
	{
		float wetter = max(damp * 0.6, water), over; float3 base, bumpy = Turn(normalize(here.xyz));
		coat = lerp(coat, float3(1, lerp(0.35, 0.02, water), 0.02), wetter);
		n = wetter > 0 ? n : bumpy;
		Shares(own, coat, saturate(-dot(bumpy, v)), saturate(-dot(n, v)), base, over);
		base *= 1 - water; // what is rough lies under it
		bool first = frac(Dice(at + 53).y + e.x) < over / max(over + Most(base), 1e-4);
		rough = first ? max(coat.y, 0.01) : max((own.a - 0.1) / 0.9, 0.02);
		if (!first) n = bumpy;
		much = a.x * (over + Most(base));
	}
	float wide = rough * rough, side = sqrt(r.y * 0.95 / (1 - r.y * 0.95)) * wide, turn = r.x * 6.2832;
	float3 t = normalize(cross(n, abs(n.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0))), m = normalize(n + (t * cos(turn) + cross(n, t) * sin(turn)) * side);
	float3 way = reflect(v, m);
	way = normalize(way - n * min(dot(way, n) - 0.01, 0) * 2);
	float f = ours ? much : much * (ahead + (1 - ahead) * pow(1 - saturate(dot(-v, m)), 5) * (1 - rough * 0.6));
	// Faint ones are followed less often, and count for more then
	float likely = saturate(f * 6 + 0.02);
	f = frac(Dice(floor(at / TOGETHER) + 37).x + d.w) > likely ? 0 : f / likely;
	return float4(World(way), min(f, 0.999) + dark);
}
#else
// The picture with what rays found in it
float4 main(float2 uv : TEXCOORD0, float2 at : VPOS) : COLOR
{
	float4 x = tex2Dlod(Scene, float4(uv, 0, 0)), way = tex2Dlod(Ways, float4(uv, 0, 0));
	float dark = floor(way.w / 2), f = way.w - dark * 2;
	float3 seen = tex2Dlod(Seen, float4(uv, 0, 0)).rgb;
	seen *= min(1, 20 / max(max(seen.r, max(seen.g, seen.b)), 1e-3)); // a single lamp in a rough floor would be sparks
	float4 own = tex2Dlod(Mirrors, float4(uv, 0, 0));
	[branch] if (own.a > 0.05 && tex2Dlod(Coats, float4(uv, 0, 0)).a > 0.75)
	{
		// the same choice as before. What is under it has given away its share already
		float4 here = At(uv); float over; float3 base, n = Turn(normalize(here.xyz)), v = normalize(Place(uv, 1)); float nv = saturate(-dot(n, v));
		Shares(own, tex2Dlod(Coats, float4(uv, 0, 0)).rgb, nv, nv, base, over);
		bool first = frac(Dice(at + 53).y + e.x) < over / max(over + Most(base), 1e-4);
		if (!first) seen *= base / max(Most(base), 1e-4);
		return float4(max(x.rgb, 0) * (1 - dark / 200) * (1 - b.w) + seen * f, x.a);
	}
	return float4(max(x.rgb, 0) * (1 - dark / 200) * (1 - f) * (1 - b.w) + seen * f, x.a);
}
#endif
