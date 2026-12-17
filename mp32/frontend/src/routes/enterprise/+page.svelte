

<script lang="ts">
	import { onMount } from 'svelte';
	import { goto } from '$app/navigation';
	import Button from '#lib/components/Button.svelte';
	import Panel from '#lib/components/Panel.svelte';

	import {
		connect,
		disconnect,
		sendCommand,
		uploadFile
	} from '#lib/serial.ts';

	let connected = $state(false);
	let status = $state('Disconnected');
	let selectedFile = $state<File | null>(null);
	let progress = $state(0);
	let uploading = $state(false);
	let response = $state('');
	let error = $state('');

	onMount(async () => {
		const res = await fetch('/api/auth');

		if (res.status !== 200) {
			await goto('/login');
			return;
		}

		const user = await res.json() as { role: string };

		if (user.role !== 'enterprise') {
			await goto(user.role === 'root' ? '/admin' : '/home');
		}
	});

	async function handleLogout() {
		await fetch('/api/logout', { method: 'POST' });
		await goto('/login');
	}

	async function connectDevice() {
		error = '';
		status = 'Connecting...';

		try {
			await connect();

			connected = true;
			status = 'Connected to ESP32';
		} catch (e) {
			status = 'Disconnected';
			error = String(e);
		}
	}

	async function runCommand(command: string) {
		error = '';
		response = '';

		try {
			const result = await sendCommand(command);
			response = JSON.stringify(result, null, 4);
		} catch (e) {
			error = String(e);
		}
	}

	function selectFile(event: Event) {
		const input = event.target as HTMLInputElement;

		selectedFile = input.files?.[0] ?? null;
		progress = 0;
	}

	async function putFile() {
		if (!selectedFile)
			return;

		error = '';
		response = '';
		progress = 0;
		uploading = true;

		try {
			const result = await uploadFile(
				selectedFile,
				percentage => {
					progress = percentage;
				}
			);

			response = JSON.stringify(result, null, 4);
			status = 'Upload completed';
		} catch (e) {
			error = String(e);
			status = 'Upload failed';
		} finally {
			uploading = false;
		}
	}

	async function disconnectDevice() {
		error = '';

		try {
			const result = await sendCommand('disconnect');
			response = JSON.stringify(result, null, 4);
		} catch (e) {
			error = String(e);
		} finally {
			await disconnect();
			connected = false;
			status = 'Disconnected';
		}
	}
</script>


<svelte:head>
	<title>Enterprise | mp32</title>
</svelte:head>

<div class="mx-auto w-full max-w-5xl text-surface-100 space-y-6">

	<Panel>
		<div class="flex w-[min(80vw,64rem)] items-start justify-between gap-4">
			<div>
				<h1 class="text-2xl font-semibold">Enterprise</h1>
				<p class="mt-4 text-sm opacity-60">
					Welcome to your enterprise account.
				</p>
			</div>

			<Button onclick={handleLogout}>
				<span>Log out</span>
			</Button>
		</div>
	</Panel>

	<Panel>
		<div class="space-y-4">
			<div>
				<h2 class="text-xl font-semibold">UART connection</h2>
				<p class="mt-2 text-sm opacity-60">
					Connect to an MP32 device through USB serial.
				</p>
			</div>

			<p class="text-sm">
				Status: {status}
			</p>

			{#if !connected}
				<Button onclick={connectDevice}>
					<span>Connect ESP32</span>
				</Button>
			{:else}
				<Button onclick={disconnectDevice}>
					<span>Disconnect ESP32</span>
				</Button>
			{/if}
		</div>
	</Panel>

	{#if connected}
		<Panel>
			<div class="space-y-4">
				<div>
					<h2 class="text-xl font-semibold">Commands</h2>
					<p class="mt-2 text-sm opacity-60">
						Execute commands on the ESP32.
					</p>
				</div>

				<div class="flex flex-wrap gap-2">
					<Button onclick={() => runCommand('connect')}>
						<span>Initialize</span>
					</Button>

					<Button onclick={() => runCommand('list')}>
						<span>List files</span>
					</Button>
				</div>
			</div>
		</Panel>

		<Panel>
			<div class="space-y-4">
				<div>
					<h2 class="text-xl font-semibold">Upload MP3</h2>
					<p class="mt-2 text-sm opacity-60">
						Select an MP3 file to transfer to the SD card.
					</p>
				</div>

				<input
					type="file"
					accept=".mp3,audio/mpeg"
					onchange={selectFile}
					disabled={uploading}
					class="block w-full text-sm"
				/>

				{#if selectedFile}
					<div class="text-sm space-y-1">
						<p>File: {selectedFile.name}</p>
						<p>
							Size: {(selectedFile.size / 1024 / 1024).toFixed(2)} MB
						</p>
					</div>

					<Button
						onclick={putFile}
						disabled={uploading}
					>
						<span>{uploading ? 'Uploading...' : 'Upload'}</span>
					</Button>
				{/if}

				{#if uploading}
					<div class="space-y-2">
						<p class="text-sm">Uploading: {progress}%</p>
						<progress
							value={progress}
							max="100"
							class="w-full"
						></progress>
					</div>
				{/if}
			</div>
		</Panel>
	{/if}

	{#if error}
		<Panel>
			<div class="space-y-2">
				<h2 class="text-lg font-semibold">Error</h2>
				<pre class="text-sm whitespace-pre-wrap break-all">{error}</pre>
			</div>
		</Panel>
	{/if}

	{#if response}
		<Panel>
			<div class="space-y-2">
				<h2 class="text-lg font-semibold">ESP32 response</h2>
				<pre class="text-sm whitespace-pre-wrap break-all">{response}</pre>
			</div>
		</Panel>
	{/if}

</div>
