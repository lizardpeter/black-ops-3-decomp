// Audio driver startup. The names of these two mixer structures are unknown.
// The constructor at 140085F20 initializes two of each, then another 0x4B00
// individual blocks starting at 14D764480.

struct sd_mix_block
{
	float samples[8];
};

struct sd_mix_pair_a
{
	char pad00[0x20];
	sd_mix_block first[512];
	char pad4020[0x60];
	sd_mix_block second[256];
	char pad6080[0x1D0];
};
static_assert(sizeof(sd_mix_pair_a) == 0x6250, "first mixer stride");

struct sd_mix_pair_b
{
	char pad00[0x210];
	sd_mix_block first[256];
	sd_mix_block second[512];
	char pad6210[0x4450];
};
static_assert(sizeof(sd_mix_pair_b) == 0xA660, "second mixer stride");

extern sd_mix_block *sub_141D9C4E0(sd_mix_block *block);

// 142658B90
sd_mix_pair_a *sub_142658B90(sd_mix_pair_a *pair)
{
	for (sd_mix_block &block : pair->first)
		sub_141D9C4E0(&block);
	for (sd_mix_block &block : pair->second)
		sub_141D9C4E0(&block);
	return pair;
}

// 142658C00
sd_mix_pair_b *sub_142658C00(sd_mix_pair_b *pair)
{
	for (sd_mix_block &block : pair->first)
		sub_141D9C4E0(&block);
	for (sd_mix_block &block : pair->second)
		sub_141D9C4E0(&block);
	return pair;
}
