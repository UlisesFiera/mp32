
<svelte:head>
	<title>Pair</title>
</svelte:head>

<script lang="ts">
	let status = 'Not connected';
	let metadata = '';
	let error = '';

	const SERVICE_UUID = 0x00FF;
	const CHARACTERISTIC_UUID = 0xFF01;

	
    async function connect() {
        error = '';
        metadata = '';

        try {
            status = 'Selecting device';

            const device = await navigator.bluetooth.requestDevice({
                filters: [{ services: [SERVICE_UUID] }]
            });

            status = 'Connecting';

            const server = await device.gatt?.connect();

            if (!server)
                throw new Error('GATT connection failed');

            status = 'Discovering service';

            const service = await server.getPrimaryService(SERVICE_UUID);

            status = 'Discovering characteristic';

            const characteristic = await service.getCharacteristic(
                CHARACTERISTIC_UUID
            );

            status = 'Reading metadata';

            const value = await characteristic.readValue();

            console.log('Raw BLE response:', value);
            console.log('Decoded metadata:', new TextDecoder().decode(value));

            metadata = ne wTextDecoder().decode(value);

            status = 'Metadata received';
        } catch (err) {
            status = 'Failed';
            error = err instanceof Error ? err.message : String(err);
            console.error(err);
        }
    }

</script>

<section class="mx-auto w-full max-w-5xl">
	<h1 class="text-2xl font-semibold">Pair</h1>

	<button onclick={connect}>
		Connect to MP32
	</button>

	<p>Status: {status}</p>

	{#if error}
		<p>Error: {error}</p>
	{/if}

	{#if metadata}
		<pre>{metadata}</pre>
	{/if}
</section>
