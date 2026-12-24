// Distances are fractions of the configured maximum, in ray space.
// L(i) = L(0) * (7/4)^i and sum(L, 0..7) = 1.
static const float SHAFT_LOG_STRIDE = 0.8073549220576041;
static const float SHAFT_INV_GROWTH = 4.0 / 3.0;
static const float SHAFT_FIRST = 0.75 / ( 87.96388244628906 - 1.0 );
