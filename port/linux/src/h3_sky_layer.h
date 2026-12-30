/*
H3_SKY_LAYER.H

A Halo 3 sky's layer drawn through its own atmosphere setting. Halo 3 scatters each sky material by the setting the
material names - or the frame's, or none (a sun's card) - and only then blends it over the layers behind it, so one
setting for all of a pixel's layers cannot be right. The translated fragment programs of the sky model's draws end in
this: the drawn colour (the root of its light) squared, times the extinction, plus the inscatter, its root again; a layer
that is added takes the extinction alone, and adds its light to that behind it.

The values (h3_frame.c h3_sky_layer_shader) are the draws' h2u, the name Halo 2 mode's own passes use on both renderers.
*/
#ifndef H3_SKY_LAYER_H
#define H3_SKY_LAYER_H

/* (the pixel shader key's hdr, after xgpu_tone_map.h's tags and the object light's) */
#define H3_SKY_LAYER_TAG (NUMBER_OF_XGPU_HDR_TAGS + 1)
#define H3_SKY_LAYER_ADDED_TAG (NUMBER_OF_XGPU_HDR_TAGS + 2)
#define H3_SKY_LAYER_VALUES 18

/* h2u: 0 the viewport in the target; 1 the eye, z near; 2 3 4 the world vector a unit of view depth at the viewport's
first corner, and what it gains across it and down it (2.w z far; 3.w 4.w 11.w what lights the layer); 5 the sun's direction, g; 6 its light, sea level; 7 8
the rayleigh and mie betas and heights; 9 10 their theta terms, the distance bias, the most distance; 11 the exposure
the layer was made at (x), the sky model's scale (y), the dome's mean light as drawn (z); 12..17 as 5..10, the dome's
own setting: what an added layer has behind it.

The frame holds the root of its light and blending adds there: x over a light b makes (sqrt b + x)^2, not b + x^2. Over a
bright haze that burned a sun's glow and the clouds round it out, so an added layer draws sqrt(b + light) - sqrt(b), b the
light its pixel's dome and haze have */
/* (the functions alone: a program with its own h2u declares it - h3_sky_maps.inc) */
#define H3_SKY_LAYER_FUNCTIONS_BODY \
	"void h3_sky_air(int at, vec3 v, float far, out vec3 extinction, out vec3 inscatter)\n" \
	"{\n" \
	"	float c = dot(v / max(far, 1e-4), h2u[at].xyz), g = h2u[at].w;\n" \
	"	float dist = min(max(far + h2u[at + 4].w, 0.0), h2u[at + 5].w);\n" \
	"	float view_height = max(h2u[1].z - h2u[at + 1].w, 0.0), scene_height = max(h2u[1].z + v.z - h2u[at + 1].w, 0.0);\n" \
	"	float diff = view_height - scene_height, hm = h2u[at + 2].w, hp = h2u[at + 3].w;\n" \
	"	float dm = exp(-view_height / hm), dp = exp(-view_height / hp);\n" \
	"	if (diff * diff > 0.001)\n" \
	"	{\n" \
	"		dm = (exp(-scene_height / hm) - dm) * hm / diff;\n" \
	"		dp = (exp(-scene_height / hp) - dp) * hp / diff;\n" \
	"	}\n" \
	"	extinction = exp(-(h2u[at + 2].xyz * dm + h2u[at + 3].xyz * dp) * dist);\n" \
	"	float hg = pow(max(1.0 + g - 2.0 * g * c, 1e-4), -1.5);\n" \
	"	vec3 total = h2u[at + 2].xyz + h2u[at + 3].xyz;\n" \
	"	inscatter = h2u[at + 1].xyz / max(total, vec3(1e-9)) * step(vec3(1e-9), total) * (h2u[at + 4].xyz * (1.0 + c * c) +\n" \
	"		h2u[at + 5].xyz * (1.0 - g * g) * hg) * (1.0 - extinction) * h2u[11].x;\n" \
	"}\n" \
	"vec3 h3_sky_layer(vec3 drawn, bool haze)\n" \
	"{\n" \
	"	vec2 at = (gl_FragCoord.xy - h2u[0].xy) / h2u[0].zw;\n" \
	"	vec3 v = h2u[2].xyz + h2u[3].xyz * at.x + h2u[4].xyz * at.y, extinction, inscatter;\n" \
	"	float z_near = h2u[1].w, z_far = h2u[2].w;\n" \
	/* (the sky model stands round the eye at a fraction of its size: its place is that many times as far) */ \
	"	v *= z_near * z_far / (z_far - gl_FragCoord.z * (z_far - z_near)) * h2u[11].y;\n" \
	"	float far = length(v);\n" \
	"	h3_sky_air(5, v, far, extinction, inscatter);\n" \
	"	vec3 light = drawn * drawn * vec3(h2u[3].w, h2u[4].w, h2u[11].w) * extinction;\n" \
	"	if (haze)\n" \
	"		return sqrt(max(light + inscatter, vec3(0.0)));\n" \
	"	h3_sky_air(12, v, far, extinction, inscatter);\n" \
	"	vec3 behind = max(vec3(h2u[11].z) * extinction + inscatter, vec3(0.0));\n" \
	"	return sqrt(behind + light) - sqrt(behind);\n" \
	"}\n"

__attribute__((unused)) static const char h3_sky_layer_functions[] =
	"uniform vec4 h2u[18];\n"
	H3_SKY_LAYER_FUNCTIONS_BODY;

/* the tag of a draw now, 0 none: the sky's layers over what is behind them, or added to it */
#define H3_SKY_LAYER_DRAW_TAG() \
	(!D3D__RenderState[D3DRS_ALPHABLENDENABLE] || D3D__RenderState[D3DRS_DESTBLEND] == D3DBLEND_INVSRCALPHA ? H3_SKY_LAYER_TAG : \
	D3D__RenderState[D3DRS_DESTBLEND] == D3DBLEND_ONE ? H3_SKY_LAYER_ADDED_TAG : 0)

#endif
