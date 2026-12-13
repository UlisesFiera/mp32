#include "../components/audio_distribution/main/audio_distribution.h"
#include "../../card/main/card_mounter.h"

void    app_main(void)
{
    mount_sd_card();
    bluetooth_init();
}
