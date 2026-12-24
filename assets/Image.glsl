//@include Tone.glsl
//@include ViewModes.glsl
vec3 saturate(vec3 x)
{
    return clamp(x, vec3(0.0), vec3(1.0));
}

vec4 cubic(float x)
{
    float x2 = x * x;
    float x3 = x2 * x;
    vec4 w;
    w.x =   -x3 + 3.0*x2 - 3.0*x + 1.0;
    w.y =  3.0*x3 - 6.0*x2       + 4.0;
    w.z = -3.0*x3 + 3.0*x2 + 3.0*x + 1.0;
    w.w =  x3;
    return w / 6.0;
}

vec4 BicubicTexture(in sampler2D tex, in vec2 coord)
{
	// размер самой текстуры: свечение считается в разрешении рендера, а не окна
	vec2 resolution = vec2(textureSize(tex, 0));

	coord *= resolution;

	float fx = fract(coord.x);
    float fy = fract(coord.y);
    coord.x -= fx;
    coord.y -= fy;

    fx -= 0.5;
    fy -= 0.5;

    vec4 xcubic = cubic(fx);
    vec4 ycubic = cubic(fy);

    vec4 c = vec4(coord.x - 0.5, coord.x + 1.5, coord.y - 0.5, coord.y + 1.5);
    vec4 s = vec4(xcubic.x + xcubic.y, xcubic.z + xcubic.w, ycubic.x + ycubic.y, ycubic.z + ycubic.w);
    vec4 offset = c + vec4(xcubic.y, xcubic.w, ycubic.y, ycubic.w) / s;

    vec4 sample0 = texture(tex, vec2(offset.x, offset.z) / resolution);
    vec4 sample1 = texture(tex, vec2(offset.y, offset.z) / resolution);
    vec4 sample2 = texture(tex, vec2(offset.x, offset.w) / resolution);
    vec4 sample3 = texture(tex, vec2(offset.y, offset.w) / resolution);

    float sx = s.x / (s.x + s.y);
    float sy = s.z / (s.z + s.w);

    return mix( mix(sample3, sample2, sx), mix(sample1, sample0, sx), sy);
}

vec3 ColorFetch(vec2 coord)
{
 	return texture(iChannel0, coord).rgb;   
}

vec3 BloomFetch(vec2 coord)
{
 	return BicubicTexture(iChannel3, coord).rgb;   
}

vec3 Grab(vec2 coord, const float octave, const vec2 offset)
{
 	float scale = exp2(octave);
    
    coord /= scale;
    coord -= offset;

    return BloomFetch(coord);
}

vec2 CalcOffset(float octave)
{
    vec2 offset = vec2(0.0);
    
    vec2 padding = vec2(10.0) / vec2(textureSize(iChannel3, 0));   // как в проходе, где свечение раскладывали
    
    offset.x = -min(1.0, floor(octave / 3.0)) * (0.25 + padding.x);
    
    offset.y = -(1.0 - (1.0 / exp2(octave))) - padding.y * octave;

	offset.y += min(1.0, floor(octave / 3.0)) * 0.35;
    
 	return offset;   
}

vec3 GetBloom(vec2 coord)
{
 	vec3 bloom = vec3(0.0);
    
    
    bloom += Grab(coord, 1.0, vec2(CalcOffset(0.0))) * 1.0;
    bloom += Grab(coord, 2.0, vec2(CalcOffset(1.0))) * 1.5;
	bloom += Grab(coord, 3.0, vec2(CalcOffset(2.0))) * 1.0;
    bloom += Grab(coord, 4.0, vec2(CalcOffset(3.0))) * 1.5;
    bloom += Grab(coord, 5.0, vec2(CalcOffset(4.0))) * 1.8;
    bloom += Grab(coord, 6.0, vec2(CalcOffset(5.0))) * 1.0;
    bloom += Grab(coord, 7.0, vec2(CalcOffset(6.0))) * 1.0;
    bloom += Grab(coord, 8.0, vec2(CalcOffset(7.0))) * 1.0;

	return bloom;
}

// Как дыру видит EHT на 230 ГГц: картинка размыта лучом телескопа (гауссиана,
// ширина ~0.48 диаметра тени, как 20 мкс дуги при тени M87* в 42 мкс), остаётся
// только яркость, поверх - шум приёмников, палитра afmhot как на опубликованных снимках.
float EhtHash(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233)) + iTime * 61.7) * 43758.5453); }

vec3 Afmhot(float x) {
    x = clamp(x, 0.0, 1.0);
    return vec3(clamp(2.0 * x, 0.0, 1.0), clamp(2.0 * x - 0.5, 0.0, 1.0), clamp(2.0 * x - 1.0, 0.0, 1.0));
}

vec3 EhtView(vec2 uv) {
    float sigma = max(g_ehtSigmaPx, 1.0);
    vec2 px = 1.0 / iResolution.xy;
    float sum = 0.0, wsum = 0.0;
    const int N = 256;
    // поворот спирали слегка гуляет по пикселям: без ряби и без зерна
    float rot = EhtHash(floor(uv * iResolution.xy / 4.0)) * 0.6;
    for (int i = 0; i < N; i++) {
        // спираль Фогеля радиусом 2.5 sigma, вес - гауссиана
        float r = sqrt((float(i) + 0.5) / float(N)) * 2.5 * sigma;
        float a = float(i) * 2.39996323 + rot;
        vec2 o = vec2(cos(a), sin(a)) * r;
        float w = exp(-0.5 * r * r / (sigma * sigma));
        vec3 c = ColorFetch(uv + o * px);
        sum += w * dot(c, vec3(0.3, 0.5, 0.2));
        wsum += w;
    }
    float L = sum / max(wsum, 1e-6);
    // яркость линейная, как на снимках EHT (температура яркости), только мягкий верх
    L = L / (1.0 + 0.25 * L);
    L += (EhtHash(floor(uv * iResolution.xy / 6.0)) - 0.5) * 0.012;  // шум приёмников, слабый
    return Afmhot(L);
}

// Радиотелескоп (одна антенна или небольшая решётка): картинка размыта диаграммой
// направленности - гауссианой в ~1% кадра, яркость в логарифме (радиокарты так и
// рисуют: динамический диапазон огромный), ложные цвета и изолинии через 3 дБ.
vec3 RadioView(vec2 uv) {
    float sigma = max(iResolution.x * 0.006, 2.0);
    vec2 px = 1.0 / iResolution.xy;
    float sum = 0.0, wsum = 0.0;
    const int N = 96;
    float rot = EhtHash(floor(uv * iResolution.xy / 4.0)) * 0.6;
    for (int i = 0; i < N; i++) {
        float r = sqrt((float(i) + 0.5) / float(N)) * 2.5 * sigma;
        float a = float(i) * 2.39996323 + rot;
        float w = exp(-0.5 * r * r / (sigma * sigma));
        vec3 c = ColorFetch(uv + vec2(cos(a), sin(a)) * r * px);
        sum += w * dot(max(c, 0.0), vec3(0.3, 0.5, 0.2));
        wsum += w;
    }
    float L = sum / max(wsum, 1e-6);
    float db = 10.0 * log(max(L, 1e-6)) / log(10.0);
    float x = clamp((db + 30.0) / 34.0, 0.0, 1.0);
    // палитра cubehelix (Green 2011): яркость растёт монотонно
    float ang = 6.2831853 * (0.5 / 3.0 + (-1.5) * x);
    float amp = 1.2 * x * (1.0 - x) / 2.0;
    vec3 col = x + amp * vec3(-0.14861 * cos(ang) + 1.78277 * sin(ang), -0.29227 * cos(ang) - 0.90649 * sin(ang), 1.97294 * cos(ang));
    // изолинии
    float lv = (db + 30.0) / 3.0;
    float fw = fwidth(lv);
    float iso = 1.0 - smoothstep(0.0, 1.2 * fw, abs(fract(lv) - 0.5) * 2.0 - 1.0 + 1.2 * fw);
    col = mix(col, vec3(1.0), 0.25 * iso * step(0.05, x));
    col += (EhtHash(floor(uv * iResolution.xy / 3.0)) - 0.5) * 0.01;   // шум приёмника, неподвижный
    return clamp(col, 0.0, 1.0);
}

void mainImage( out vec4 fragColor, in vec2 fragCoord )
{    vec2 uv = fragCoord.xy / iResolution.xy;
    if (g_ehtMode == 1) { fragColor = vec4(EhtView(uv), 1.0); return; }
    if (g_telescopeMode == 1) { fragColor = vec4(RadioView(uv), 1.0); return; }
    if (g_viewMode == 1) { fragColor = vec4(VmXray(uv), 1.0); return; }
    if (g_pixelateMode == 1) {
        float pixels = 120.0;
        uv = floor(uv * pixels) / pixels;
    }
    vec3 color = vec3(0.0);
    if (g_chromAb > 0.0) {
        color.r = ColorFetch(uv + vec2(g_chromAb, 0.0)).r;
        color.g = ColorFetch(uv).g;
        color.b = ColorFetch(uv - vec2(g_chromAb, 0.0)).b;
    } else {
        color = ColorFetch(uv);
    }
    
    
    // у планет ореол от bloom выглядит как вклейка - там его почти нет. Сумма весов
    // GetBloom около 10: при 0.02 добавлялось ~20% размытого кадра - ореол вокруг диска
    // и серая пелена по небу, как на снимке через грязное стекло
    vec4 layer = texture(g_layerTex, uv);
    if (g_layerShow > 0) {
        // проверка слоёв: линейный свет, только гамма - ни свечения, ни кривой
        vec3 c = g_layerShow == 1 ? layer.rgb : (g_layerShow == 2 ? color * (1.0 - layer.a) : (g_layerShow == 3 ? color * layer.a : color + layer.rgb));
        fragColor = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
        return;
    }
    // одно правило на все сцены: светится только яркое, слабый фон пелены не даёт
    vec3 bl = max(GetBloom(uv), 0.0);
    float bY = dot(bl, vec3(0.2126, 0.7152, 0.0722)) * 0.1;
    color += bl * g_bloomK * bY / (bY + 0.6);
    

    
    if (g_bhOn < 0.5 && g_bodyN == 0) {
        // Глаз привыкает к яркости не всего кадра, а каждого места: яркое облако чуть
        // прикрываем, тёмное приоткрываем, мелкие перепады не трогаем. Среднее по округе
        // берём из уровней свечения, широких, чтобы у края не было каймы.
        vec3 ls = Grab(uv, 5.0, CalcOffset(4.0)) + Grab(uv, 6.0, CalcOffset(5.0)) + Grab(uv, 7.0, CalcOffset(6.0));
        float la = max(dot(ls, vec3(0.2126, 0.7152, 0.0722)) / 3.0, 0.0);
        color *= clamp(pow((la + 0.03) / 0.20, -0.12), 0.78, 1.04);
        // и местный контраст: волокно против своей ближней округи, иначе вблизи газ - мыло
        float ln_ = dot(Grab(uv, 3.0, CalcOffset(2.0)) + Grab(uv, 4.0, CalcOffset(3.0)), vec3(0.2126, 0.7152, 0.0722)) * 0.5;
        float lp = dot(max(color, 0.0), vec3(0.2126, 0.7152, 0.0722));
        color *= clamp(pow((lp + 0.03) / (max(ln_, 0.0) + 0.03), 0.17), 0.74, 1.18);
    }
    if (g_viewMode >= 2) color = VmScope(uv, fragCoord) + bl * g_bloomK * bY / (bY + 0.6) * (g_viewMode == 4 ? 0.4 : 1.0);
    else
    // компактные источники - после местной экспозиции: звезда не должна темнить газ вокруг
    color += layer.rgb;
    vec3 hdr = max(color, 0.0);
    // дыра снята с чуть большей выдержкой, кривая у всех сцен одна
    if (g_bhOn > 0.5) hdr *= 1.3;
    {
        // одна кривая по яркости (Tone.glsl), оттенок не трогаем: по каналам Марс кислотный
        float Y = dot(hdr, vec3(0.2126, 0.7152, 0.0722)), y = ToneY(Y);
        vec3 h = hdr * (y / max(Y, 1e-6));
        // мягкое плечо по каналам: яркий красный уходит в оранжевый и жёлтый, как у раскалённого
        // тела на плёнке, и только самое яркое белеет. Ничего не срезается
        vec3 over = max(h - 0.62, 0.0);
        h = min(h, vec3(0.62)) + 0.38 * min((1.0 - exp(-over / 0.38)) / 0.80, 1.0);
        h += (1.0 - h) * 0.10 * (1.0 - exp(-dot(over, vec3(0.3333)) * 0.8));
        color = pow(saturate(h), vec3(1.0 / 2.2));
    }

    if (g_thermalMode == 1) {
        float lum = dot(color, vec3(0.299, 0.587, 0.114));
        color = vec3(lum * 2.0, lum * 0.5, 1.0 - lum);
        if (lum > 0.8) color = vec3(1.0, 1.0, 0.8);
        else if (lum > 0.5) color = vec3(1.0, 0.2, 0.0);
    }

    // шум в одну ступень вывода: без него слабый ореол обрывается ровным контуром. Чистый чёрный не трогаем
    vec3 p3 = fract(vec3(fragCoord.xyx) * 0.1031); p3 += dot(p3, p3.yzx + 33.33);
    vec3 q3 = fract(vec3(fragCoord.yxy + 71.7) * 0.0973); q3 += dot(q3, q3.zyx + 31.32);
    color += (fract((p3.x + p3.y) * p3.z) - fract((q3.x + q3.y) * q3.z)) / 255.0 * smoothstep(0.0, 0.3 / 255.0, max(color.r, max(color.g, color.b)));
    fragColor = vec4(color, 1.0);

}
