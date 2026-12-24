in vec2 vLocalPos;
in vec2 vUv;

uniform sampler2D uBackdrop;
uniform vec2 uSize;
uniform vec2 uBackdropSize;
uniform vec2 uUvMin;
uniform vec2 uUvMax;
uniform vec2 uLightPos;
uniform vec2 uVelocity;
uniform vec2 uRippleOrigin;
uniform vec4 uSurfaceColor;
uniform vec4 uTintColor;
uniform vec4 uHighlightColor;
uniform float uRadius;
uniform float uOpacity;
uniform float uIsLight;
uniform float uHasBackdrop;
uniform float uSheenStrength;
uniform float uTopRimOpacity;
uniform float uSaturationBoost;
uniform float uRefractionStrength;
uniform float uDispersionStrength;
uniform float uShowBorder;
uniform float uBorderWidth;
uniform float uPointerInside;
uniform float uLiquidPulse;
uniform float uRippleProgress;
uniform float uRippleStrength;

out vec4 fragColor;

// Continuous-curvature squircle / capsule SDF (Apple HIG G2 geometry).
// Smoothly transitions between superellipse corners (cards/sheets) and
// circular end-caps (full pills/dock capsules).
float sdSquircle(vec2 p, vec2 halfSize, float r) {
    float minHalf = max(min(halfSize.x, halfSize.y), 1.0);
    float cr = clamp(r, 0.0, minHalf);
    if (cr < 0.5) {
        vec2 q = abs(p) - halfSize;
        return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
    }

    float pillFactor = smoothstep(0.76, 0.98, cr / minHalf);
    float n = mix(2.75, 2.05, pillFactor);
    float shoulder = min(cr * mix(1.20, 1.0, pillFactor), minHalf);
    vec2 q = abs(p) - (halfSize - vec2(shoulder));

    if (q.x > 0.0 && q.y > 0.0) {
        float se = pow(pow(q.x, n) + pow(q.y, n), 1.0 / n);
        return se - shoulder;
    }
    return max(q.x, q.y) - shoulder;
}

vec2 clampToSampleRect(vec2 uv, vec2 halfTexel) {
    vec2 lo = uUvMin + halfTexel;
    vec2 hi = max(lo, uUvMax - halfTexel);
    return clamp(uv, lo, hi);
}

// Fast 5-tap micro-frosted diffusion + restrained crown-glass RGB dispersion.
// Only 7 texture fetches total per glass pixel.
vec3 sampleRefractedBackdrop(vec2 baseUv, vec2 offR, vec2 offG, vec2 offB, vec2 frostStep, vec2 halfTexel) {
    vec2 uvG = clampToSampleRect(baseUv + offG, halfTexel);
    vec2 uvR = clampToSampleRect(baseUv + offR, halfTexel);
    vec2 uvB = clampToSampleRect(baseUv + offB, halfTexel);

    float gCenter = texture(uBackdrop, uvG).g;
    float rMain = texture(uBackdrop, uvR).r;
    float bMain = texture(uBackdrop, uvB).b;

    vec2 d1 = frostStep * vec2(0.75, 0.75);
    vec2 d2 = frostStep * vec2(-0.75, 0.75);
    vec3 blurSum = texture(uBackdrop, clampToSampleRect(uvG + d1, halfTexel)).rgb
                 + texture(uBackdrop, clampToSampleRect(uvG - d1, halfTexel)).rgb
                 + texture(uBackdrop, clampToSampleRect(uvG + d2, halfTexel)).rgb
                 + texture(uBackdrop, clampToSampleRect(uvG - d2, halfTexel)).rgb;
    vec3 frosted = blurSum * 0.25;

    vec3 dispersed = vec3(rMain, gCenter, bMain);
    // Keep curved rim crisper for lensing magnification, center slightly silkier.
    return mix(dispersed, frosted, 0.38);
}

vec3 adjustVibrancy(vec3 col, float satBoost, float brightness, float contrast) {
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    vec3 sat = mix(vec3(luma), col, 1.0 + satBoost);
    vec3 c = (sat - 0.5) * (1.0 + contrast) + 0.5 + brightness;
    return clamp(c, 0.0, 1.0);
}

void main() {
    vec2 halfSize = uSize * 0.5;
    vec2 p = vLocalPos - halfSize;
    float minDim = max(min(uSize.x, uSize.y), 1.0);
    float cr = clamp(uRadius, 0.0, minDim * 0.5);

    float dist = sdSquircle(p, halfSize, cr);
    float aa = clamp(fwidth(dist), 0.75, 1.5);
    float shapeMask = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, dist);
    if (shapeMask <= 0.002)
        discard;

    // Central-difference analytical normal (smooth across curves, zero quad-edge artifacts)
    float eps = 0.8;
    float dx = sdSquircle(p + vec2(eps, 0.0), halfSize, cr)
             - sdSquircle(p - vec2(eps, 0.0), halfSize, cr);
    float dy = sdSquircle(p + vec2(0.0, eps), halfSize, cr)
             - sdSquircle(p - vec2(0.0, eps), halfSize, cr);
    vec2 grad = vec2(dx, dy);
    float gradLen = length(grad);
    vec2 normal2D = (gradLen > 1e-4) ? (grad / gradLen) : vec2(0.0, -1.0);

    // Flat, razor-thin Apple Liquid Glass edge meniscus (NO puffy 3D pillow dome)
    float innerDist = max(-dist, 0.0);
    float bevelWidth = clamp(minDim * 0.14, 3.0, 9.5);
    float bevelT = clamp(innerDist / bevelWidth, 0.0, 1.0);
    float edgeCurve = 1.0 - bevelT;
    // Ultra-flat crystal center; delicate refraction bends strictly in the outer meniscus
    float meniscusSlope = pow(edgeCurve, 2.4);

    // Subtle silky expanding liquid ripple (never a harsh shockwave ring)
    float rippleDelta = 0.0;
    float rippleHighlight = 0.0;
    vec2 rippleDir = vec2(0.0);
    if (uRippleStrength > 0.002) {
        vec2 rp = vLocalPos - uRippleOrigin * uSize;
        float rDist = length(rp);
        rippleDir = (rDist > 0.5) ? (rp / rDist) : vec2(0.0);
        float maxR = length(uSize) * 1.05;
        float waveR = uRippleProgress * maxR;
        float band = max(24.0, minDim * 0.36);
        float deltaR = (rDist - waveR) / band;
        float ring = exp(-deltaR * deltaR * 1.25);
        float wave = sin(deltaR * 3.0);
        rippleDelta = ring * wave * uRippleStrength * 0.45;
        rippleHighlight = ring * smoothstep(1.3, 0.0, abs(deltaR)) * uRippleStrength;
        normal2D = normalize(normal2D + rippleDir * (rippleDelta * 0.38));
    }

    // Refracted backdrop sampling (crisp flat interior + silky edge meniscus lensing)
    float isLight = step(0.5, uIsLight);
    vec3 glassTint = mix(uSurfaceColor.rgb, uTintColor.rgb, uTintColor.a);
    vec3 baseRgb = glassTint;
    float baseAlpha = uSurfaceColor.a;

    if (uHasBackdrop > 0.5) {
        float refractPx = clamp(minDim * 0.08, 2.5, 9.0)
                        * uRefractionStrength
                        * (1.0 + uLiquidPulse * 0.32);
        vec2 shiftPx = -normal2D * (meniscusSlope * refractPx)
                     + uVelocity * (0.032 * (0.25 + meniscusSlope));
        if (uRippleStrength > 0.002)
            shiftPx += rippleDir * (rippleDelta * clamp(minDim * 0.06, 2.5, 7.5));

        vec2 sampleSpan = max(uUvMax - uUvMin, vec2(1e-4));
        vec2 pxToUv = sampleSpan / max(uSize, vec2(1.0));
        vec2 baseUv = uUvMin + vUv * sampleSpan;
        vec2 halfTexel = 0.5 / max(uBackdropSize, vec2(1.0));

        // Whisper-soft chromatic split strictly on the very edge meniscus
        float disp = (0.045 + 0.065 * edgeCurve)
                   * uDispersionStrength
                   * (1.0 + uLiquidPulse * 0.25);
        vec2 offG = shiftPx * pxToUv;
        vec2 offR = shiftPx * (1.0 - disp) * pxToUv;
        vec2 offB = shiftPx * (1.0 + disp) * pxToUv;

        // Silky flat frost across the pane so background color breathes cleanly behind text
        float frostPx = mix(1.05, 3.10, bevelT) * mix(0.95, 1.15, isLight);
        vec3 refracted = sampleRefractedBackdrop(baseUv, offR, offG, offB, frostPx * pxToUv, halfTexel);
        refracted = adjustVibrancy(
            refracted,
            uSaturationBoost * (1.0 + 0.16 * edgeCurve),
            mix(0.01, 0.06, isLight),
            mix(0.03, 0.02, isLight));

        // Airy Apple Liquid Glass transparency scaled cleanly with surface alpha
        // (lets 10% feel genuinely crystal clear and 95% dense frosted while keeping 42% identical).
        float tintMix = clamp(uSurfaceColor.a * 0.85 + uTintColor.a * 0.25, 0.06, 0.90);
        baseRgb = mix(refracted, glassTint, tintMix);
        float airyFloor = clamp(uSurfaceColor.a * 0.72, 0.0, 0.28);
        baseAlpha = clamp(
            uSurfaceColor.a + (1.0 - uSurfaceColor.a) * (airyFloor + 0.08 * edgeCurve),
            0.0,
            1.0);
    }

    // Subtle grazing-angle normal (flat optical sheet, NOT a 3D convex pillow)
    float tiltAngle = clamp(meniscusSlope * 0.42 + abs(rippleDelta) * 0.18, 0.0, 0.72);
    vec3 N = normalize(vec3(normal2D * sin(tiltAngle), cos(tiltAngle)));
    vec3 V = vec3(0.0, 0.0, 1.0);

    vec2 lightOffset = (uLightPos - vec2(0.5)) * 1.6 + clamp(uVelocity * 0.006, vec2(-0.24), vec2(0.24));
    vec3 L1 = normalize(vec3(lightOffset, 1.05));
    vec3 L2 = normalize(vec3(-lightOffset.x * 0.85, -lightOffset.y * 0.85, 0.85));
    vec3 H1 = normalize(L1 + V);
    vec3 H2 = normalize(L2 + V);

    // Restrained Fresnel grazing sheen
    float ndotv = clamp(dot(N, V), 0.0, 1.0);
    float fresnel = 0.02 + 0.98 * pow(1.0 - ndotv, 3.6);

    float specSharp = pow(max(dot(N, H1), 0.0), 42.0);
    float specBroad = pow(max(dot(N, H1), 0.0), 7.0);
    float specOpp   = pow(max(dot(N, H2), 0.0), 28.0);

    vec2 lightDir2D = normalize(lightOffset + vec2(-0.0001, -0.0001));
    float dirDot = dot(normal2D, lightDir2D);
    float topCatch = pow(max(dirDot, 0.0), 1.35);
    float oppCatch = pow(max(-dirDot, 0.0), 1.6);

    // Razor-sharp 1px optical hairline edge (zero thick fuzzy plastic bevel!)
    float rimStroke = smoothstep(max(uBorderWidth * 1.05, 1.05), 0.0, innerDist) * uShowBorder;
    float causticBand = exp(-pow((innerDist - bevelWidth * 0.42) / max(bevelWidth * 0.30, 1.6), 2.0));
    float caustic = causticBand * (0.20 + 0.80 * max(-dirDot, 0.0)) * (0.35 + 0.65 * uLiquidPulse);

    // Very soft, wide pointer light sheen
    float pointerDist = length((vUv - uLightPos) * vec2(uSize.x / max(uSize.y, 1.0), 1.0));
    float poolRadius = mix(1.15, 0.85, uPointerInside);
    float sheenPool = smoothstep(poolRadius, 0.0, pointerDist);
    sheenPool *= sheenPool;

    // Whisper-soft chromatic edge hint
    float prismBand = smoothstep(bevelWidth * 0.55, 0.0, innerDist) * edgeCurve * uDispersionStrength;
    vec3 prismColor = mix(vec3(1.0, 0.90, 0.94), vec3(0.80, 0.92, 1.0), 0.5 + 0.5 * dirDot);

    float themeSpecScale = mix(1.0, 1.10, isLight);
    vec3 hi = uHighlightColor.rgb;

    vec3 lightRgb = vec3(0.0);
    float lightAlpha = 0.0;

    // Delicate surface wash reacting smoothly to cursor light
    float poolAlpha = sheenPool * uSheenStrength * mix(
        mix(0.028, 0.065, uPointerInside),
        mix(0.12, 0.22, uPointerInside),
        isLight);
    lightRgb += hi * poolAlpha;
    lightAlpha += poolAlpha * 0.35;

    // Whisper Fresnel edge clarity (no puffy 3D white band!)
    float fGlow = fresnel * edgeCurve * mix(0.045, 0.11, isLight) * (1.0 + uLiquidPulse * 0.35);
    lightRgb += hi * fGlow;
    lightAlpha += fGlow * 0.45;

    // Crisp 1px top-left & subtle opposite specular hairline (the signature iOS 26 edge!)
    float rimIntensity = (topCatch * uTopRimOpacity * mix(1.0, 1.12, uPointerInside)
                        + oppCatch * mix(0.16, 0.40, isLight)
                        + 0.09 * mix(1.0, 1.8, isLight))
                       * (0.70 + 0.30 * specSharp + 0.20 * specOpp)
                       * (1.0 + uLiquidPulse * 0.25);
    float rimAlpha = rimStroke * clamp(rimIntensity * mix(0.68, 0.80, isLight), 0.0, 0.88);
    lightRgb += hi * rimAlpha;
    lightAlpha += rimAlpha;

    // Restrained specular glint (flat crystal, zero pillow shading)
    float bevelSpec = (specSharp * 0.18 + specBroad * 0.045 + specOpp * 0.08)
                    * edgeCurve * themeSpecScale * mix(0.42, 0.65, isLight)
                    * (1.0 + uLiquidPulse * 0.32);
    lightRgb += hi * bevelSpec;
    lightAlpha += bevelSpec * 0.45;

    // Subtle internal light caustic
    float causticAlpha = caustic * mix(0.032, 0.068, isLight);
    lightRgb += mix(hi, prismColor, 0.30) * causticAlpha;
    lightAlpha += causticAlpha * 0.35;

    // Whisper chromatic dispersion on curved edge
    float prismAlpha = prismBand * mix(0.048, 0.10, isLight) * (1.0 + uLiquidPulse * 0.25);
    lightRgb += prismColor * prismAlpha;
    lightAlpha += prismAlpha * 0.28;

    // Silky fluid tap/click light wave
    if (uRippleStrength > 0.002) {
        float ripAlpha = rippleHighlight * mix(0.11, 0.20, isLight);
        lightRgb += mix(hi, prismColor, 0.18) * ripAlpha;
        lightAlpha += ripAlpha * 0.45;
    }

    // Ultra-fine outer contact hairline
    float outerBand = smoothstep(aa * 1.0, 0.0, abs(dist + aa * 0.3)) * uShowBorder;
    vec3 outerColor = mix(vec3(0.0), vec3(0.078, 0.078, 0.086), isLight);
    float outerAlpha = outerBand * mix(0.18, 0.055, isLight);

    // Final premultiplied composite
    vec3 premulRgb = baseRgb * baseAlpha + lightRgb;
    float outAlpha = clamp(baseAlpha + lightAlpha, 0.0, 1.0);

    // Blend outer contact hairline cleanly on the outermost pixel (exact premultiplied SrcOver)
    float contactWeight = outerAlpha * (1.0 - rimAlpha * 0.55);
    premulRgb = outerColor * contactWeight + premulRgb * (1.0 - contactWeight);
    outAlpha = clamp(outAlpha + contactWeight * (1.0 - outAlpha), 0.0, 1.0);

    fragColor = vec4(premulRgb * (shapeMask * uOpacity), outAlpha * shapeMask * uOpacity);
}
