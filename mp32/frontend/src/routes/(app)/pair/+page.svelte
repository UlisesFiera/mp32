<svelte:head>
	<title>Pair | mp32</title>
</svelte:head>

<script lang="ts">
	let device: BluetoothDevice | undefined;
	let metadata = '';
	let status = 'Not connected';
	let error = '';

	const SERVICE_UUID = 0x00FF;
	const CHARACTERISTIC_UUID = 0xFF01;

	async function connect() {
		error = '';
		metadata = '';

		try {
			if (!navigator.bluetooth) {
				throw new Error('Web Bluetooth is not supported by this browser.');
			}

			status = 'Searching for MP32...';

            device = await navigator.bluetooth.requestDevice({
                acceptAllDevices: true,
                optionalServices: [SERVICE_UUID]
            });

			status = 'Connecting...';

			const server = await device.gatt?.connect();

			if (!server) {
				throw new Error('Could not connect to GATT server.');
			}

			status = 'Connected';

			const service = await server.getPrimaryService(SERVICE_UUID);
			const characteristic = await service.getCharacteristic(
				CHARACTERISTIC_UUID
			);

			const value = await characteristic.readValue();
			const decoder = new TextDecoder();

			metadata = decoder.decode(value);
			metadata = JSON.stringify(JSON.parse(metadata), null, 2);

			status = 'Metadata received';
		} catch (err) {
			status = 'Connection failed';
			error = err instanceof Error ? err.message : String(err);
		}
	}
</script>

<section class="mx-auto w-full max-w-5xl">
	<h1 class="text-2xl font-semibold">Pair</h1>

	<button onclick={connect}>
		Connect to MP32
	</button>

	<p>{status}</p>

	{#if error}
		<p>{error}</p>
	{/if}

	{#if metadata}
		<h2>Received metadata</h2>
		<pre>{metadata}</pre>
	{/if}
</section>
