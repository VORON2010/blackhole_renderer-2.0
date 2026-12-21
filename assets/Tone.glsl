// Одна кривая на все сцены без дыры и точная обратная к ней. Вставляется в BufferA и Image
// на место //@tone. Кадр до неё линейный: слои складываются как свет.
// Рейнхард по яркости с белой точкой 5 и носком: слабый фон неба уходит в чёрный, а не в муть.
float ToneToe() { return g_bodyN > 0 ? 0.010 : 0.035; }
float ToneY(float Y) {
    float y = min(Y * (1.0 + Y / 25.0) / (1.0 + Y), 1.0), t = ToneToe();
    return y * y * (1.0 + t) / (y + t + 1e-9);
}
float ToneInvY(float y) {
    float t = ToneToe();
    y = clamp(y, 0.0, 0.97) / (1.0 + t);
    y = 0.5 * (y + sqrt(y * y + 4.0 * y * t));
    float q = 1.0 - y;
    return 12.5 * (sqrt(q * q + 0.16 * y) - q);
}
