// How much fog is between two places. air: thickness, height of its ground, how much higher until a third is left
float Sum(float z, float high) { return z < 0 ? z : high * (1 - exp(-z / high)); }
float Between(float3 p, float3 q, float3 air)
{
	float far = length(q - p), low = p.z - air.y, high = q.z - air.y;
	if (air.z <= 0) return air.x * far;
	return air.x * far * (abs(high - low) > 0.5 ? (Sum(high, air.z) - Sum(low, air.z)) / (high - low) : exp(-max(low, 0) / air.z));
}
