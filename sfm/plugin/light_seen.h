// One of Luster's own lights, as all shaders get them
const static float PI = 3.14159265;

struct Light
{
	float4 at;    // place, 0: a ball, 1: a sun, 2: a ball with a cone, 3: a rectangle, 4: an ellipse. 0.4 more when it has no shadows
	float4 x;     // an axis, half the size along it. Of a ball: its radius
	float4 y;
	float4 z;     // where it points, 1 when it doesn't get brighter close to a ball than at its surface
	float4 shine; // how bright its surface is, one over the distance it ends at
	float4 more;  // diffuse, specular, what its cone is multiplied with and what is added
};

float2 Dice(float2 at)
{
	float3 mix = frac(at.xyx * float3(0.1031, 0.1030, 0.0973));
	mix += dot(mix, mix.yzx + 33.33);
	return frac((mix.xx + mix.yz) * mix.zy);
}
void Basis(float3 n, out float3 s, out float3 t) { s = normalize(cross(n, abs(n.z) < 0.9 ? float3(0, 0, 1) : float3(1, 0, 0))); t = cross(n, s); }

// A light as seen from a place: a flat shape around its middle
struct Seen { float3 middle, x, y; float much; bool round; };
Seen See(Light l, float3 p)
{
	Seen s = (Seen)0;
	float3 to = l.at.xyz - p;
	s.middle = to; s.x = l.x.xyz * l.x.w; s.y = l.y.xyz * l.y.w; s.much = 1;
	s.round = l.at.w < 2.5 || l.at.w > 3.5;
	float dist = length(to);
	[branch] if (l.at.w < 2.5)
	{
		float r = l.x.w, all = r;
		if (l.at.w > 0.5 && l.at.w < 1.5) { to = -l.z.xyz; dist = 1; }
		else if (l.z.w < 0.5) r *= dist / sqrt(max(dist * dist - r * r, 1e-2 * r * r)); // the part of a ball that is seen from here
		// Too small a shape can't be measured, so it is larger and darker
		float least = max(r, dist * 0.004);
		s.much = r * r / (least * least);
		float3 x, y; Basis(to / dist, x, y);
		s.middle = to; s.x = x * least; s.y = y * least;
		if (l.at.w > 1.5)
		{
			float ahead = dot(-to, l.z.xyz);
			float2 side = float2(dot(to, l.x.xyz), dot(to, l.y.xyz)) / max(ahead, 1e-4);
			s.much *= ahead > 0 ? smoothstep(0, 1, saturate(1 / sqrt(1 + dot(side, side)) * l.more.z + l.more.w)) : 0;
		}
	}
	else s.much = dot(-to, l.z.xyz) > 0;
	float end = dist * l.shine.w;
	if (l.shine.w > 0) { end *= end; end = saturate(1 - end * end); s.much *= end * end; }
	return s;
}

// Some place on a light
float3 Some(Seen s, float kind, float2 r)
{
	float2 on = r * 2 - 1;
	if (s.round) { sincos(r.x * 2 * PI, on.y, on.x); on *= sqrt(r.y); }
	return (s.middle + s.x * on.x + s.y * on.y) * (kind > 0.5 && kind < 1.5 ? 60000 : 1) * (frac(kind) > r.y * 0.4 ? 1e-4 : 1); // too short for anything to be in the way
}
