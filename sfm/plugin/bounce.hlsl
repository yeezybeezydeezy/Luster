// Light that goes from one surface to another, as rays.hlsl finds it, and the shadows of what is close
#if defined(COLOUR)
// What a surface looks like in even light. It is drawn right after SFM has drawn it, with the same corners and textures
sampler Base : register(s0);
sampler Arm : register(s10);
float4 tint : register(c220);  // of Luster's materials. w: times its roughness, below 0 without the alpha of the texture
float4 maps : register(c221);  // 1 for a map with metal first, times its metal, 1 when there is such a map, 1 when rays look for what it mirrors
float4 shine : register(c222); // what it mirrors straight ahead when it is no metal
float4 lacquer : register(c223); // how much there is, its roughness, what it mirrors straight ahead
struct Out { float4 colour : COLOR0, mirrors : COLOR1, coat : COLOR2; };
float4 Root(float3 x) { return float4(sqrt(saturate(x)) * 0.98 + 0.01, MAP); } // nothing at all is where nothing was drawn
#if COLOUR == 3
// Hair of SFMHair has no texture. Its colour is worked out as in its own shader, and lights.hlsl gets to know what it needs to shine on it like that
float4 root : register(c0), tip : register(c3), looks : register(c10), blend : register(c50), streak : register(c51), middle : register(c52), rest : register(c57);
float4 Hash(float4 p) { p = frac(p * 0.1031); p *= p + 33.33; p *= p + p; return frac(p); }
Out main(float4 hair : TEXCOORD0, float3 way : TEXCOORD1, float3 facing : TEXCOORD3, float4 on : TEXCOORD7)
{
	Out o;
	bool skin = on.w < 0.999;
	clip(skin ? 1 : rest.y - hair.y);
	clip(on.w * (skin ? rest.z : 1) - 0.98 * frac(sin(dot(floor(on.xyz * 70), float3(12.9898, 78.233, 37.719))) * 43758.5453));
	float4 r1 = Hash(floor(hair.x + 0.5) + float4(0, 7.3, 63.1, 211)), r2 = Hash(r1 * 911 + 3.7);
	float turn = saturate((hair.y - blend.x) * blend.y + 0.5), lock = frac(floor((hair.x + 0.5) / 64) * 0.6180340 + 0.31);
	float3 s = lerp(lerp(root.rgb, tip.rgb, turn), middle.rgb, middle.w * saturate(1.5 - abs(turn * 3 - 1.5))), t = normalize(way);
	s = lerp(s, streak.rgb, !skin && lock < blend.z && r2.w < 0.88 ? smoothstep(0, 0.2, hair.y - blend.w + 0.15 * r2.y - 0.05) : 0);
	s *= max(1 + (hair.z * (0.68 + 0.64 * r1.z) - 1) * streak.w, 0.1) * (1.07 - 0.17 * hair.y * hair.y) * (1 + 0.3 * root.w);
	o.colour = Root(exp(-3.3 * max(s * (r2.z < tip.w ? 0.2 : 1), 0.02)));
	o.mirrors = float4(facing * 0.5 + 0.5, 0.1 + 0.9 * saturate(looks.x * (0.85 + 0.3 * r2.y) * (1 - 0.45 * root.w)));
	t /= abs(t.x) + abs(t.y) + abs(t.z);
	o.coat = float4((t.z < 0 ? (1 - abs(t.yx)) * (t.xy >= 0 ? 1 : -1) : t.xy) * 0.5 + 0.5, hair.w, 0.1 + 0.3 * saturate(looks.y * (1 - hair.y * hair.y * rest.w) * (0.5 + r1.z) / 3)); // below 0.45 it is hair
	return o;
}
#elif COLOUR >= 4
// Eyes: what is under the iris, and the iris itself
// SFM leaves out how they face and is wrong about how far they are, so that is put right as well
sampler Iris : register(s1);
float4 round : register(c220), ahead : register(c221); // the middle of the eye, and what gives the distance
struct Eye { float4 colour : COLOR0, mirrors : COLOR1, coat : COLOR2, front : COLOR3; };
#if COLOUR == 4
Eye main(float2 uv : TEXCOORD0, float2 on : TEXCOORD1, float3 at : TEXCOORD7)
{
	float4 iris = tex2D(Iris, on);
	float3 x = lerp(tex2D(Base, uv).rgb, iris.rgb, iris.a);
#else
// The iris lies behind a lens, as in SFM's shader of the same name
sampler Shade : register(s3);
float4 wide : register(c0), ball : register(c1), right : register(c2), down : register(c3), from : register(c4), corner : register(c5), lens : register(c6);
Eye main(float2 uv : TEXCOORD0, float3 look : TEXCOORD2, float4 at : TEXCOORD3, float3 out_ : TEXCOORD4)
{
	float3 to = from.xyz - ball.xyz, way = normalize(at.xyz - from.xyz);
	float b = dot(to, way), inside = b * b - dot(to, to) + lens.y * lens.y;
	float4 p = float4(inside > 0 ? from.xyz + way * (-b - sqrt(inside)) : ball.xyz + out_ * lens.y, 1);
	float2 on = float2(dot(right, p), dot(down, p)), deep = tex2D(Base, on).z * look.xy * lens.w / (1 - look.z);
	on = on * 0.5 + float2(deep.x, -deep.y) - 0.25;
	on = on * (1 + (saturate(wide.x) * 2.5 - 1.25) * (saturate(length(on) * 5) - 1)) + 0.5;
	float3 x = tex2D(Iris, on).rgb * lerp(corner.rgb, 1, tex2D(Shade, uv).rgb);
#endif
	Eye o;
	o.front = float4(normalize(at.xyz - round.xyz), dot(ahead, float4(at.xyz, 1)));
	o.colour = Root(x); o.mirrors = float4(0.2, 0.2, 0.2, 0.15); o.coat = float4(0, 0, 0, 0.5); // wet
	return o;
}
#else
Out main(float4 uv : TEXCOORD0)
{
	Out o = (Out)0;
	float4 x = tex2D(Base, uv.xy);
	#if COLOUR == 2
	float4 arm = tex2D(Arm, uv.xy);
	float metal = saturate(maps.z > 0 ? (maps.x > 0 ? arm.r : arm.b) * maps.y : maps.y), rough = saturate(maps.z > 0 ? arm.g * abs(tint.w) : tint.w < 0 ? -tint.w : x.a * tint.w);
	x.rgb *= tint.rgb;
	o.mirrors = float4(sqrt(saturate(lerp(shine.rgb, x.rgb, metal))), 0.1 + 0.9 * rough);
	o.coat = float4(lacquer.xyz, maps.w > 0 ? 1 : 0.5); // else only the lights need to know
	x.rgb *= 1 - metal;
	#endif
	o.colour = Root(x.rgb);
	return o;
}
#endif
#else
sampler Scene : register(s0);
sampler Front : register(s1);  // normals in the world, distance ahead
sampler Colours : register(s2);
sampler Before : register(s3); // the light
float4 across : register(c0);  // axes of the camera. w: what turns places on the screen into places
float4 up : register(c1);
float4 back : register(c2);
float4 lens : register(c3);    // middle of the screen, how far it sees, rays
float4 a : register(c4);       // strength, reach, thickness, saturation
float4 b : register(c5);       // light that bounces again, shade in corners, its size, only the light
float4 c : register(c6);       // STEP 2: dice. Before that: where in its pixels the light was looked for, from the middle. zw: size of a pixel of the light
float4 d : register(c7);       // STEP 0: the way and size of a step. STEP 2: where the lamp is, for the camera

float4 At(float2 uv) { return tex2Dlod(Front, float4(uv, 0, 0)); }
float3 Place(float2 uv, float far) { return float3(((uv - 0.5) * float2(2, -2) + lens.xy) * float2(across.w, up.w) * far, -far); }
float2 OnScreen(float3 p) { return (p.xy / float2(across.w, up.w) / -p.z - lens.xy) * float2(0.5, -0.5) + 0.5; }
float3 Turn(float3 n) { return float3(dot(n, across.xyz), dot(n, up.xyz), dot(n, back.xyz)); }
float3 Colour(float2 uv, float3 seen)
{
	float3 x = tex2Dlod(Colours, float4(uv, 0, 0)).rgb;
	float3 y = saturate((x - 0.01) / 0.98);
	return max(x.r, max(x.g, x.b)) > 0.005 ? y * y : 0.4 * seen / (max(seen.r, max(seen.g, seen.b)) + 0.1);
}

// Where every pixel begins in a sequence that goes on through all samples
float2 Dice(float2 at)
{
	float3 mix = frac(at.xyx * float3(0.1031, 0.1030, 0.0973));
	mix += dot(mix, mix.yzx + 33.33);
	return frac((mix.xx + mix.yz) * mix.zy);
}

#if STEP == 0
// Smooth, but only within a surface
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	float2 asked = uv + c.xy;
	float4 here = At(asked), sum = 0; float all = 0, far = here.a * lens.z;
	if (here.a <= 0) return 0;
	float3 n = Turn(here.xyz), p = Place(asked, far);
	for (int i = -3; i <= 3; i++)
	{
		float2 to = uv + d.xy * i;
		float4 there = At(to + c.xy);
		float off = abs(dot(Place(to + c.xy, there.a * lens.z) - p, n));
		float w = exp(-i * i / 6.0) * saturate(1 - off / (0.4 + far * 0.004)) * pow(saturate(dot(Turn(there.xyz), n)), 8) + (i == 0) * 1e-3;
		sum += tex2Dlod(Scene, float4(to, 0, 0)) * w; all += w;
	}
	return sum / all;
}
#elif STEP == 2
// Keeps only what something close by hides from a lamp. a: strength, reach, thickness
float4 main(float2 uv : TEXCOORD0, float2 at : VPOS) : COLOR
{
	float4 here = At(uv);
	clip(here.a - 1e-7);
	float far = here.a * lens.z, hit = -1, last = far;
	float3 n = normalize(Turn(here.xyz)), p = Place(uv, far) + n * (0.03 + far * 0.001), way = d.xyz - p;
	float dist = length(way), reach = min(a.y, dist * 0.95);
	way /= dist;
	if (way.z > 0) reach = min(reach, (-p.z - 0.5) / way.z);
	float3 q = p + way * reach, from = float3(OnScreen(p), -1 / p.z), to = float3(OnScreen(q), -1 / q.z) - from;
	float2 dice = frac(Dice(at) + c.xy);
	[loop] for (int k = 0; k < 16; k++)
	{
		float along = (k + dice.x) / 16;
		float3 now = from + to * along;
		if (max(abs(now.x - 0.5), abs(now.y - 0.5)) > 0.5) break;
		float4 other = At(now.xy);
		float there = other.a * lens.z, ray = 1 / now.z;
		// not the same surface a little further on: between corners it is flatter than its normals say
		bool same = ray - there < 1.5 && dot(Turn(other.xyz), n) > 0.5;
		if (there > 0 && !same && ray > there + 0.02 + 0.001 * there && ray < there + a.z + abs(ray - last)) { hit = a.x * saturate((1 - along) * 3); break; }
		last = ray;
	}
	clip(hit - dice.y - 1e-4); // a part of the samples makes a part of the shadow
	return 0;
}
#else
// The picture with the light added. Scene is the picture, Before the light, which may be half as large
float4 main(float2 uv : TEXCOORD0) : COLOR
{
	float4 x = tex2Dlod(Scene, float4(uv, 0, 0)), here = At(uv), light = 0;
	if (here.a <= 0) return b.w > 0 ? float4(x.rgb * (1 - b.w), x.a) : x;
	float far = here.a * lens.z, all = 0;
	float3 n = Turn(here.xyz), p = Place(uv, far);
	float2 between = (uv - c.xy) / c.zw - 0.5, first = (floor(between) + 0.5) * c.zw, part = frac(between);
	for (int i = 0; i < 4; i++)
	{
		float2 o = float2(i % 2, i / 2), to = first + o * c.zw;
		float4 there = At(to + c.xy);
		float w = (o.x ? part.x : 1 - part.x) * (o.y ? part.y : 1 - part.y) * (saturate(1 - abs(dot(Place(to + c.xy, there.a * lens.z) - p, n)) / (0.4 + far * 0.004)) * saturate(dot(Turn(there.xyz), n)) + 1e-3);
		light += tex2Dlod(Before, float4(to, 0, 0)) * w; all += w;
	}
	light /= max(all, 1e-6);
	float3 add = max(lerp(dot(light.rgb, float3(0.2126, 0.7152, 0.0722)), light.rgb, a.w), 0) * a.x;
	float shade = 1 - saturate(light.a * 1.5) * b.y;
	return float4(lerp(max(x.rgb, 0) * shade + add * Colour(uv, max(x.rgb, 0)), add, b.w), x.a);
}
#endif
#endif
