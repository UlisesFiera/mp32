#include "../components/audio_distribution/main/audio_distribution.h"
#include "../components/card/main/card_mounter.h"
#include "../components/album_register/main/album_register.h"
#include "../components/usb/main/usb.h"

void    app_main(void)
{
    mount_sd_card();
    usb_controller();
    // ESP_ERROR_CHECK(bluetooth_init());
    // ESP_ERROR_CHECK(album_register_init());
    // ESP_ERROR_CHECK(audio_distribution_start());
    // ESP_ERROR_CHECK(audio_distribution_stop());
    // ESP_ERROR_CHECK(bluetooth_deinit());
}
