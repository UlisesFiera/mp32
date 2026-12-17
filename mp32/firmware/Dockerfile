FROM        espressif/idf:v5.5

ENV         ADF_PATH=/opt/esp/esp-adf

RUN         git clone --recursive --branch release/v2.x \
                https://github.com/espressif/esp-adf.git "$ADF_PATH" \
            && "$ADF_PATH/install.sh" \
            && python "$IDF_PATH/tools/idf_tools.py" install xtensa-esp-elf

WORKDIR     /project

COPY        monitor.py /project/monitor.py
