
#version 330 core
in vec3 in_position;
in vec3 in_normal;
in vec2 in_params;  // x = ring phase [0,1], y = tube angle [0,2*pi]

uniform float u_time;
uniform float u_pulse;
uniform float u_aspect;
uniform int u_object;  // 0 = inner, 1 = checker floor, 2 = spectrum outer
uniform int u_mirror;
uniform sampler2D u_spectrum; // periodic 1D profile stored in a 4608x1 row texture
uniform float u_outer_major;
uniform float u_outer_tube;
uniform float u_displace;
uniform float u_inner_scale;

out vec3 v_position;
out vec3 v_normal;
out float v_phase;

const float PI = 3.141592653589793;
const float FLOOR_Y = -3.18;
const vec3 CAMERA = vec3(0.0, 2.80, 9.3);
const vec3 TARGET = vec3(0.0, -0.30, 0.0);

mat3 rotate_x(float a) {
	return mat3(1., 0., 0., 0., cos(a), sin(a), 0., -sin(a), cos(a));
}
mat3 rotate_y(float a) {
	return mat3(cos(a), 0., -sin(a), 0., 1., 0., sin(a), 0., cos(a));
}
mat3 rotate_z(float a) {
	return mat3(cos(a), sin(a), 0., -sin(a), cos(a), 0., 0., 0., 1.);
}

// FFT frequency-band values wrap exactly around the full ring.
float spectrum_level(float phase) {
	return clamp(textureLod(u_spectrum, vec2(phase, 0.5), 0.0).r, 0.0, 1.0);
}

// The INNER edge and top/bottom of the thin tube remain smooth; only its
// OUTER side grows into sculpted frequency-spectrum peaks.
vec3 spectral_ring_position(float phase, float tube_angle) {
	float u = phase * (2.0 * PI);
	float cv = cos(tube_angle);
	float sv = sin(tube_angle);
	float facing = max(cv, 0.0);
	float falloff = facing * facing * facing * facing;
	float displacement = u_displace * spectrum_level(phase) * falloff;
	float rho = u_outer_major + u_outer_tube * cv + displacement;
	return vec3(rho * cos(u), u_outer_tube * sv, rho * sin(u));
}

void main() {
	vec3 position = in_position;
	vec3 normal = in_normal;
	v_phase = in_params.x;

	if (u_object == 0) {
		// Preserve the ChromeGold v1.1 shape and its bass-only size pulse.
		float ax = 0.50 + u_time * 0.3625;
		float ay = 0.22 + u_time * 0.4625;
		float az = 0.09 * sin(u_time * 0.2875);
		mat3 rotation = rotate_z(az) * rotate_y(ay) * rotate_x(ax);
		position = rotation * in_position * (u_inner_scale * (1.0 + u_pulse));
		normal = rotation * in_normal;
		position.y += 0.18;
	} else if (u_object == 2) {
		float phase = in_params.x;
		float v = in_params.y;
		position = spectral_ring_position(phase, v);

		// Finite difference normals follow the *actual* deformed surface.
		// This also keeps checkerboard/environment reflections chrome-like.
		const float du = 1.0 / 4608.0;
		const float dv = 0.010;
		vec3 tangent_u = spectral_ring_position(phase + du, v)
		                - spectral_ring_position(phase - du, v);
		vec3 tangent_v = spectral_ring_position(phase, v + dv)
		                - spectral_ring_position(phase, v - dv);
		normal = normalize(cross(tangent_v, tangent_u));

		// 25% faster than v2, rotation is independent of spectrum strength.
		float ax = 0.88 + 0.25 * sin(u_time * 0.225);
		float ay = 0.55 + u_time * 0.525;
		float az = 0.18 + 0.20 * sin(u_time * 0.325);
		mat3 rotation = rotate_z(az) * rotate_y(ay) * rotate_x(ax);
		position = rotation * position;
		normal = rotation * normal;
		position.y += 0.18;
	}

	if (u_mirror != 0 && u_object != 1) {
		position.y = 2.0 * FLOOR_Y - position.y;
		normal.y = -normal.y;
	}

	v_position = position;
	v_normal = normalize(normal);

	vec3 forward = normalize(TARGET - CAMERA);
	vec3 right = normalize(cross(forward, vec3(0., 1., 0.)));
	vec3 up = cross(right, forward);
	vec3 relative = position - CAMERA;
	float depth = dot(relative, forward);
	float focal = 1.0 / tan(radians(48.0) * 0.5);
	const float near = 0.1;
	const float far = 75.0;
	gl_Position = vec4(
		dot(relative, right) * focal / max(u_aspect, 0.1),
		dot(relative, up) * focal,
		((far + near) / (far - near)) * depth - (2. * far * near) / (far - near),
		depth
	);
}
