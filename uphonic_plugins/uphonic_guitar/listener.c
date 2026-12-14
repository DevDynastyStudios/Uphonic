#define MAX_TAPS 16

typedef enum Upg_ListenerType;
enum {
	UPG_LISTENER_DIRECT,
	UPG_LISTENER_PICKUP
};

typedef struct
{
	uint8_t* strings_arr;
	uint8_t strings_count;

} Upg_Listener;

typedef struct Upg_StringTap
{
	double weight;
	uint32_t node;
} Upg_StringTap;

void upg_listener_direct()
{

}

// Merge multiple listeners to form a single output
void upg_listener_direct_merge()
{

}

void upg_listener_pickup()
{

}

// Merge multiple listeners to form a single output
void upg_listener_pickup_merge()
{

}