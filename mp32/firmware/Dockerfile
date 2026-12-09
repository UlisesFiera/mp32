FROM        espressif/idf:latest

RUN         python "$IDF_PATH/tools/idf_tools.py" install xtensa-esp-elf

WORKDIR     /project

COPY        monitor.py /project/monitor.py
