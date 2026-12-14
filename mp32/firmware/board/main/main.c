#include "../components/audio_distribution/main/audio_distribution.h"
#include "../components/card/main/card_mounter.h"
#include "../components/album_register/main/album_register.h"

void    app_main(void)
{
    mount_sd_card();
    gatt_server_init();
    // ESP_ERROR_CHECK(bluetooth_init());
    // ESP_ERROR_CHECK(audio_distribution_start());
    // audio_distribution_stop();
    // bluetooth_deinit()
}
