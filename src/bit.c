/*======================================================================
 * U64 bitwise operations
 *======================================================================*/
static U64 get_bit(U64 u, int b) {
	ASSERT(b >= 0 && b <= 63);
	return (u >> b) & (U64)1u;
}

// get least significant bit index
static int get_ls1b(U64 u) {
	ASSERT(u);
	// TODO stdc_first_trailing_zero_ull(b); // if using stdbit.
	unsigned long index;
#ifdef WINDOWS
	_BitScanForward64(&index, u);
#endif
	return index;
}

// get most significant bit index
static int get_ms1b(U64 u) {
	ASSERT(u);
	// TODO stdc_first_trailing_zero_ull(b); // if using stdbit.
	unsigned long index;
#ifdef WINDOWS
	_BitScanReverse64(&index, u);
#endif
	return index;
}

static int get_pop_count(U64 u) {
#ifdef WINDOWS
	return (int)__popcnt64(u); 
#endif
	// TODO return (int)stdc_count_ones(*b); // if using stdbit.h
}

// populate list with indices of all '1' bits in u
static int serialize(U64 u, unsigned int* list) {
	// TODO stdc_first_trailing_zero_ull(b); // if using stdbit.
	unsigned long index;
	int count = 0;
#ifdef WINDOWS
	while(_BitScanForward64(&index, u)) {
#endif
		*list++ = index;
		ASSERT((int)index >= 0 && (int)index <= 63);
		u &= u - 1;
		count++;
	}
	return count;
}

static void set_bit(U64* u, int b) {
	ASSERT(u);
	ASSERT(b >= 0 && b <= 63);
	*u |= (U64)1u << b;
}

// set field in u of width w starting at bit b to value 
static void set_field(U64* u, U64 value, int w, int b) {
	ASSERT(u);
	ASSERT(w > 0 && w < 64);
	ASSERT(b >= 0 && b <= 63);
	ASSERT(b + w <= 64);
	ASSERT(value >> w == 0u);
	// zero field in U64
	*u &= ~((((U64)1u << w) - 1) << b);
	// set field
	*u |= value << b;
}
