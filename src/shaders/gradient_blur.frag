#version 440

layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    vec2 resolution;
    vec4 pillRect;       // centerX, centerY, halfW, halfH (logical px)
    vec4 panelRect;      // centerX, centerY, halfW, halfH (0 when collapsed)
    float panelRadius;
    float pillBlur;      // frosted glass blur inside the oval search bar (~10 px)
    float blurMin;       // starting backdrop blur right outside the oval (~6 px)
    float blurMax;       // strong backdrop blur across the rest of the screen (~28 px)
    float gradientSpan;  // px over which blur smoothly radiates out from the oval
    float reveal;        // 0..1 open/close progress
    float dimAlpha;      // cool dark veil intensity across the backdrop
};

layout(binding = 1) uniform sampler2D source;

float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

void main() {
    vec2 uv = qt_TexCoord0;
    vec2 pos = uv * resolution;

    // Exact Euclidean distance from the extended oval search bar (radius = halfH).
    float d = sdRoundedBox(pos - pillRect.xy, pillRect.zw, pillRect.w);
    float outside = smoothstep(-0.75, 0.75, d);

    // Smooth radial gradient coming out of the oval search bar.
    float t = clamp(max(d, 0.0) / max(gradientSpan, 1.0), 0.0, 1.0);
    float grad = pow(smoothstep(0.0, 1.0, t), 0.80);

    // Backdrop blur radiates smoothly from blurMin near the bar out to heavy blurMax.
    float backdropRadius = mix(blurMin, blurMax, grad);

    // Keep an open results/AI panel softly frosted too.
    if (panelRect.z > 1.0 && panelRect.w > 1.0) {
        float dPanel = sdRoundedBox(pos - panelRect.xy, panelRect.zw, panelRadius);
        if (dPanel < 0.0) {
            backdropRadius = max(backdropRadius, 18.0);
        }
    }

    float radius = mix(pillBlur, backdropRadius, outside) * reveal;

    vec3 color;
    if (radius < 0.35) {
        color = texture(source, uv).rgb;
    } else {
        vec2 texel = 1.0 / max(resolution, vec2(1.0));
        const int SAMPLES = 48;
        const float GOLDEN_ANGLE = 2.39996323;
        float angleOffset = fract(sin(dot(pos, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;

        vec3 accum = texture(source, uv).rgb * 0.12;
        float weightSum = 0.12;

        for (int i = 0; i < SAMPLES; ++i) {
            float fi = (float(i) + 0.5) / float(SAMPLES);
            float rn = sqrt(fi);
            float angle = float(i) * GOLDEN_ANGLE + angleOffset;
            vec2 offset = vec2(cos(angle), sin(angle)) * (rn * radius) * texel;
            float w = exp(-1.75 * rn * rn);
            accum += texture(source, clamp(uv + offset, vec2(0.001), vec2(0.999))).rgb * w;
            weightSum += w;
        }
        color = accum / weightSum;
    }

    // Subtle cool dark veil across the backdrop (ramping outward), while keeping
    // the frosted oval bar distinctly luminous and readable.
    vec3 veilColor = vec3(0.031, 0.039, 0.059);
    float backdropVeil = mix(0.10, dimAlpha, grad) * reveal;
    float pillVeil = 0.14 * reveal;
    float veil = mix(pillVeil, backdropVeil, outside);
    color = mix(color, veilColor, veil);

    // Interleaved Gradient Noise micro-dither prevents 8-bit banding across dark gradients.
    float ign = fract(52.9829189 * fract(dot(pos, vec2(0.06711056, 0.00583715))));
    color = clamp(color + vec3((ign - 0.5) / 255.0), 0.0, 1.0);

    fragColor = vec4(color, 1.0) * qt_Opacity;
}
