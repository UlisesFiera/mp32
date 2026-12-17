<svelte:head>
	<title>Pair</title>
</svelte:head>

<script lang="ts">
	interface AlbumMetadata {
		title: string;
		artwork: string;
		description: string;
		track_list: string[];
		band: string;
		record_label: string;
	}

	let status = $state('Not connected');
	let album: AlbumMetadata | null = $state(null);
	let error = $state('');

	const SERVICE_UUID = 0x00FF;
	const CHARACTERISTIC_UUID = 0xFF01;

	const PLACEHOLDER = '-';
	const ARTWORK_PLACEHOLDER = 'https://placehold.co/400x400?text=Album+Artwork';

	function getValue(value: unknown): string {
		return typeof value === 'string' && value.trim()
			? value
			: PLACEHOLDER;
	}

	function parseAlbum(data: unknown): AlbumMetadata {
		const json = data as Record<string, unknown>;

		return {
			title: getValue(json.title),
			artwork: getValue(json.artwork),
			description: getValue(json.description),
			track_list: Array.isArray(json.track_list)
				? json.track_list.map((track) => getValue(track))
				: [],
			band: getValue(json.band),
			record_label: getValue(json.record_label)
		};
	}

	async function connect() {
		error = '';
		album = null;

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
			const raw = new TextDecoder().decode(value);

			console.log('Received metadata:', raw);

			album = parseAlbum(JSON.parse(raw));

			status = 'Metadata received';
		} catch (err) {
			status = 'Failed';
			error = err instanceof Error ? err.message : String(err);
			console.error(err);
		}
	}
</script>

<section class="mx-auto w-full max-w-2xl p-6">
	<h1 class="text-2xl font-semibold">Pair</h1>

	<button onclick={connect}>
		Connect to MP32
	</button>

	<p>Status: {status}</p>

	{#if error}
		<p>Error: {error}</p>
	{/if}

	{#if album}
		<div class="mt-8">
			<img
				src={album.artwork === PLACEHOLDER
					? ARTWORK_PLACEHOLDER
					: album.artwork}
				alt="Album artwork"
				class="mx-auto aspect-square w-full max-w-sm object-cover"
			/>

			<div class="mt-6">
				<h2 class="text-3xl font-bold">{album.title}</h2>
				<p class="text-lg">{album.band}</p>
			</div>

			<p class="mt-4 whitespace-pre-wrap">{album.description}</p>

			<div class="mt-8">
				<h3 class="text-xl font-semibold">Track list</h3>

				{#if album.track_list.length > 0}
					<ol class="mt-3 list-decimal pl-6">
						{#each album.track_list as track, i}
							<li>{track}</li>
						{/each}
					</ol>
				{:else}
					<p class="mt-3">{PLACEHOLDER}</p>
				{/if}
			</div>

			<div class="mt-8">
				<p class="font-semibold">Record label</p>
				<p>{album.record_label}</p>
			</div>
		</div>
	{/if}
</section>
