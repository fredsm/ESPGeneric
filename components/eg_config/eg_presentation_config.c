#include "eg_presentation_config.h"
eg_presentation_config_t eg_presentation_config_defaults(void)
{
    return (eg_presentation_config_t){.brightness=100};
}
bool eg_presentation_config_valid(eg_presentation_config_t v)
{
    return v.brightness<=100 && (!v.timeout_seconds ||
        (v.timeout_seconds>=5 && v.timeout_seconds<=3600));
}
bool eg_presentation_config_encode(eg_presentation_config_t v, uint8_t wire[8])
{
    if (!wire || !eg_presentation_config_valid(v)) return false;
    wire[0]='E'; wire[1]='P'; wire[2]=1; wire[3]=8;
    wire[4]=v.brightness; wire[5]=(uint8_t)v.timeout_seconds;
    wire[6]=(uint8_t)(v.timeout_seconds>>8); wire[7]=0;
    return true;
}
eg_config_status_t eg_presentation_config_decode(const uint8_t wire[8], eg_presentation_config_t *v)
{
    if (!wire || !v || wire[0]!='E' || wire[1]!='P') return EG_CONFIG_INVALID;
    if (wire[2]!=1) return EG_CONFIG_UNSUPPORTED;
    eg_presentation_config_t candidate={.brightness=wire[4],
        .timeout_seconds=(uint16_t)(wire[5]|((uint16_t)wire[6]<<8))};
    if (wire[3]!=8 || wire[7] || !eg_presentation_config_valid(candidate)) return EG_CONFIG_INVALID;
    *v=candidate;
    return EG_CONFIG_LOADED;
}
