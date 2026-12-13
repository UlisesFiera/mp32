#include "../components/audio_distribution/main/audio_distribution.h"
#include "../../card/main/card_mounter.h"

void    app_main(void)
{
    mount_sd_card();
    ESP_ERROR_CHECK(bluetooth_init());
    ESP_ERROR_CHECK(audio_distribution_start());
    // audio_distribution_stop();
    // bluetooth_deinit()
}
