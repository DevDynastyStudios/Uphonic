#define WAVEGUIDE_RESOLUTION 500

typedef struct
{

}
Upg_WaveGuide;

typedef struct
{
	int16_t open_key;
	double tension;
	double axial_stiffness;
	double loss_factor;	// Energy lost during string torsion
}
Upg_String;


typedef struct
{
	Upl_Plugin* upl;
	
}
Upg_PluginSettings;