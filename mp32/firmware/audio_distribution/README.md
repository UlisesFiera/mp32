# Main Workflow
We will use A2DP (Advanced Audio Distribution Profile) as the communication channel to transfer songs, previously those songs must be compressed using SBC (Subband Codec) and the received data packets sended by A2DP would be decompressed using SBC again.

# Key Technologies
- A2DP: It handles the Bluetooth connection, manages streaming permissions, and guarantees a steady, one-way stereo audio pipeline between two devices.
- SBC: is the translator (the format): Raw audio files are too large to send smoothly over standard Bluetooth. SBC translates (compresses) that heavy audio into compact packets before sending, and translates (decompresses) them back into playable sound on the other end.