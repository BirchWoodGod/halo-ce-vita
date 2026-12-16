/*
SHADOWRUN_LAYOUTS_DATA.H

The Shadowrun prototype's multiplayer layouts for The Artifact
(missionlet): written by tools/shadowrun_layouts.py from
port/assets/shadowrun/missionlet_layouts.json; not edited by hand.
Credit: Punny88 (HCH).
*/

#define SHADOWRUN_LAYOUTS_MAP "missionlet"
#define SHADOWRUN_LAYOUTS_DEFAULT "rna_yard"
#define SHADOWRUN_LAYOUTS_CREDIT "Punny88 (HCH)"
#define SHADOWRUN_LAYOUT_MAXIMUM_STARTS 16

static struct shadowrun_layout const shadowrun_layouts[] =
{
	{
		"rna_yard", "RNA Yard",
		{ -0.71f, -0.19f, -2.75f },
		{ -14.53f, -0.62f, 0.53f },
		8,
		{
			{ -1.35f, -1.04f, -2.75f, -2.86f },
			{ -1.33f, -4.82f, -2.75f, 3.11f },
			{ -1.73f, 3.32f, -3.10f, -2.62f },
			{ -1.93f, 1.65f, -2.75f, -2.71f },
			{ -1.93f, 2.89f, -2.89f, -2.64f },
			{ -2.12f, -6.00f, -2.75f, 3.02f },
			{ -2.17f, -5.16f, -2.75f, 3.09f },
			{ -0.29f, 1.07f, -2.75f, -2.79f },
		},
		8,
		{
			{ -15.21f, -7.72f, 0.53f, 0.46f },
			{ -15.65f, -7.07f, 0.53f, 0.41f },
			{ -14.56f, -6.89f, 0.53f, 0.43f },
			{ -15.71f, -7.52f, 0.53f, 0.44f },
			{ -15.45f, -2.61f, 0.53f, 0.12f },
			{ -14.79f, -1.70f, 0.53f, 0.06f },
			{ -15.82f, -1.25f, 0.53f, 0.02f },
			{ -14.53f, -0.62f, 0.53f, -0.02f },
		},
	},
	{
		"freight_exchange", "Freight Exchange",
		{ 3.09f, -31.22f, -4.58f },
		{ -14.53f, -0.62f, 0.53f },
		6,
		{
			{ 3.99f, -34.81f, -4.58f, 2.07f },
			{ 4.99f, -34.15f, -4.58f, 2.10f },
			{ 4.80f, -36.07f, -4.58f, 2.07f },
			{ 5.81f, -35.41f, -4.58f, 2.10f },
			{ 5.62f, -37.33f, -4.58f, 2.07f },
			{ 6.63f, -36.67f, -4.58f, 2.10f },
		},
		8,
		{
			{ -15.21f, -7.72f, 0.53f, 0.46f },
			{ -15.65f, -7.07f, 0.53f, 0.41f },
			{ -14.56f, -6.89f, 0.53f, 0.43f },
			{ -15.71f, -7.52f, 0.53f, 0.44f },
			{ -15.45f, -2.61f, 0.53f, 0.12f },
			{ -14.79f, -1.70f, 0.53f, 0.06f },
			{ -15.82f, -1.25f, 0.53f, 0.02f },
			{ -14.53f, -0.62f, 0.53f, -0.02f },
		},
	},
	{
		"freight_line", "Freight Line",
		{ 14.99f, -48.43f, -4.59f },
		{ -28.30f, -8.50f, 0.53f },
		6,
		{
			{ 13.98f, -49.08f, -4.59f, 2.38f },
			{ 14.99f, -48.43f, -4.59f, 2.40f },
			{ 16.00f, -47.78f, -4.59f, 2.42f },
			{ 13.17f, -47.82f, -4.59f, 2.38f },
			{ 14.17f, -47.17f, -4.59f, 2.40f },
			{ 15.18f, -46.52f, -4.59f, 2.42f },
		},
		6,
		{
			{ -29.49f, -5.36f, 0.53f, -0.77f },
			{ -30.51f, -6.47f, 0.53f, -0.75f },
			{ -31.52f, -7.57f, 0.53f, -0.72f },
			{ -30.59f, -4.35f, 0.53f, -0.77f },
			{ -31.61f, -5.45f, 0.53f, -0.75f },
			{ -32.62f, -6.55f, 0.53f, -0.72f },
		},
	},
};
