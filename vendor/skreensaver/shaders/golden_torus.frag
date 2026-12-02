
#version 330 core
in vec3 v_position;
in vec3 v_normal;
in float v_phase;
out vec4 frag_color;

uniform int u_object;
uniform int u_mirror;
uniform float u_time;
uniform float u_rainbow_speed;

const float FLOOR_Y = -3.18;
const vec3 CAMERA = vec3(0.0, 2.80, 9.3);
const vec3 BACKGROUND = vec3(0.012, 0.014, 0.029);
const vec3 GOLD_FILTER = vec3(1.00, 0.87, 0.47);  // same ChromeGold v1.1
const vec3 TILE_RED = vec3(0.87, 0.020, 0.048);
const vec3 TILE_WHITE = vec3(0.94, 0.94, 0.92);

vec3 checker(vec2 xz) {
	vec2 uv = xz / 0.78;
	vec2 cells = floor(uv);
	float group = mod(cells.x + cells.y + 6000.0, 3.0);
	vec3 square = mix(TILE_RED, TILE_WHITE, step(0.5, group));
	vec3 average_square = (TILE_RED + 2.0 * TILE_WHITE) / 3.0;
	vec2 footprint_xy = fwidth(uv);
	float footprint = max(footprint_xy.x, footprint_xy.y);
	float clarity = 1.0 - smoothstep(0.12, 0.85, footprint);
	vec3 color = mix(average_square, square, clarity);
	vec2 f = fract(uv);
	float edge = min(min(f.x, f.y), min(1.0 - f.x, 1.0 - f.y));
	color *= 1.0 - clarity * 0.09 * (1.0 - smoothstep(0.0, 0.025, edge));
	return color;
}

vec3 studio_environment(vec3 r) {
	float h = clamp(0.50 + 0.5 * r.y, 0.0, 1.0);
	vec3 env = mix(vec3(0.012, 0.014, 0.025), vec3(0.044, 0.052, 0.076), h);
	env += vec3(0.24, 0.27, 0.32) * exp(-abs(r.y) * 8.0);
	env += vec3(1.85, 1.82, 1.65) * pow(max(dot(r, normalize(vec3(-1.3, 1.8, 1.0))), 0.0), 22.0);
	env += vec3(0.70, 0.83, 1.05) * pow(max(dot(r, normalize(vec3(1.5, 0.7, 0.2))), 0.0), 36.0);
	env += vec3(1.10, 1.05, 0.93) * smoothstep(0.982, 0.998, dot(r, normalize(vec3(0.2, 1.0, -0.8))));
	return env;
}

vec3 hsv_to_rgb(float hue) {
	vec3 p = abs(fract(vec3(hue, hue + 2.0 / 3.0, hue + 1.0 / 3.0)) * 6.0 - 3.0);
	return clamp(p - 1.0, 0.0, 1.0);
}

void main() {
	vec3 p = v_position;
	vec3 n = normalize(v_normal);
	vec3 view_direction = normalize(CAMERA - p);

	if (u_object == 1) {
		vec3 squares = checker(p.xz);
		float distance_fade = exp(-0.030 * length(p.xz));
		float light = 0.78 + 0.18 * clamp(1.0 - length(p.xz) / 20.0, 0.0, 1.0);
		float shadow = 1.0 - 0.20 * exp(-0.42 * dot(p.xz, p.xz));
		vec3 color = mix(BACKGROUND, squares * light * shadow, distance_fade);
		float near_reflection = exp(-0.21 * dot(p.xz, p.xz));
		frag_color = vec4(color, mix(1.0, 0.69, near_reflection));
		return;
	}

	// ChromeSphere-style environment: polished metal instead of diffuse paint.
	vec3 r = reflect(-view_direction, n);
	vec3 environment = studio_environment(r);
	float denom = max(abs(r.y), 0.018);
	float hit_distance = abs(FLOOR_Y - p.y) / denom;
	vec2 hit = p.xz + hit_distance * r.xz;
	vec3 reflected_tiles = checker(hit);
	if (r.y < -0.018 && p.y > FLOOR_Y && hit_distance < 85.0) {
		float visibility = 1.0 - smoothstep(12.0, 55.0, hit_distance);
		environment = mix(environment, reflected_tiles * 0.71, 0.90 * visibility);
	}

	float ndv = clamp(dot(n, view_direction), 0.0, 1.0);
	float fresnel = pow(1.0 - ndv, 5.0);
	vec3 filter_color = GOLD_FILTER;
	if (u_object == 2) {
		// A continuously shifting spectral rainbow, reflected metal rather
		// than a rainbow painted onto a matte object. White glints survive.
		// Exactly ONE whole HSV turn around ring: hue(phase=0) == hue(phase=1).
		float hue = fract(u_time * u_rainbow_speed + v_phase);
		vec3 rainbow = hsv_to_rgb(hue);
		filter_color = mix(vec3(0.74), rainbow, 0.75);
	}
	vec3 color = environment * filter_color * (0.92 + 0.12 * fresnel);

	vec3 l1 = normalize(vec3(-3.5, 6.0, 5.0) - p);
	vec3 l2 = normalize(vec3(4.0, 2.0, -3.5) - p);
	vec3 h1 = normalize(l1 + view_direction);
	vec3 h2 = normalize(l2 + view_direction);
	float s1 = pow(max(dot(n, h1), 0.0), 115.0);
	float s2 = pow(max(dot(n, h2), 0.0), 48.0);
	vec3 glint = vec3(1.0, 0.98, 0.83);
	if (u_object == 2) {
		glint = vec3(0.99, 0.99, 1.00);
	}
	color += glint * (0.30 * s1 + 0.11 * s2);
	color += (u_object == 2 ? vec3(0.010) : vec3(0.020, 0.015, 0.004)) * max(dot(n, l1), 0.0);

	if (u_mirror != 0) {
		color *= u_object == 2 ? vec3(0.50, 0.52, 0.57) : vec3(0.57, 0.54, 0.46);
	}

	color = color / (vec3(1.0) + 0.35 * color);
	color = pow(max(color, vec3(0.0)), vec3(0.87));
	frag_color = vec4(color, 1.0);
}
