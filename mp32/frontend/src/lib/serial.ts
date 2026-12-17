
const BAUDRATE = 115200;
const CHUNK_SIZE = 1024;

interface SerialPortLike {
	readable: ReadableStream<Uint8Array> | null;
	writable: WritableStream<Uint8Array> | null;
	open(options: { baudRate: number }): Promise<void>;
	close(): Promise<void>;
}

interface SerialAPI {
	requestPort(): Promise<SerialPortLike>;
}

let port: SerialPortLike | null = null;
let reader: ReadableStreamDefaultReader<Uint8Array> | null = null;
let writer: WritableStreamDefaultWriter<Uint8Array> | null = null;

let currentChunk: Uint8Array<ArrayBufferLike> = new Uint8Array(0);
let chunkOffset = 0;

const encoder = new TextEncoder();
const decoder = new TextDecoder();

function getSerialAPI(): SerialAPI {
	const serial = (navigator as Navigator & {
		serial?: SerialAPI;
	}).serial;

	if (!serial)
		throw new Error('Web Serial API is not supported by this browser');

	return serial;
}

export function isConnected(): boolean {
	return port !== null && reader !== null && writer !== null;
}

export async function connect(): Promise<void> {
	if (isConnected())
		return;

	const serial = getSerialAPI();

	port = await serial.requestPort();

	try {
		await port.open({ baudRate: BAUDRATE });

		if (!port.readable || !port.writable)
			throw new Error('Serial streams are unavailable');

		reader = port.readable.getReader();
		writer = port.writable.getWriter();

		currentChunk = new Uint8Array(0);
		chunkOffset = 0;

		// Allow the ESP32 to initialize after opening the serial port.
		await new Promise(resolve => setTimeout(resolve, 2000));
	} catch (error) {
		if (reader) {
			reader.releaseLock();
			reader = null;
		}

		if (writer) {
			writer.releaseLock();
			writer = null;
		}

		try {
			await port.close();
		} catch {
			// Port may already be closed.
		}

		port = null;
		throw error;
	}
}

export async function disconnect(): Promise<void> {
	if (!port)
		return;

	reader?.releaseLock();
	writer?.releaseLock();

	reader = null;
	writer = null;

	currentChunk = new Uint8Array(0);
	chunkOffset = 0;

	await port.close();
	port = null;
}

async function readByte(): Promise<number> {
	if (!reader)
		throw new Error('Not connected');

	while (chunkOffset >= currentChunk.length) {
		const { value, done } = await reader.read();

		if (done)
			throw new Error('Serial connection closed');

		if (!value || value.length === 0)
			continue;

		currentChunk = value;
		chunkOffset = 0;
	}

	return currentChunk[chunkOffset++];
}

async function readLine(): Promise<string> {
	const bytes: number[] = [];

	while (true) {
		const byte = await readByte();

		if (byte === 10)
			break;

		if (byte !== 13)
			bytes.push(byte);
	}

	return decoder.decode(new Uint8Array(bytes)).trim();
}

async function readJsonResponse(): Promise<any> {
	while (true) {
		const line = await readLine();

		if (!line)
			throw new Error('Empty response received');

		try {
			return JSON.parse(line);
		} catch {
			console.log('ESP32 log:', line);
		}
	}
}

async function sendJson(request: object): Promise<void> {
	if (!writer)
		throw new Error('Not connected');

	const message = JSON.stringify(request) + '\n';

	await writer.write(encoder.encode(message));
}

export async function sendCommand(command: string): Promise<any> {
	if (!isConnected())
		throw new Error('Not connected');

	await sendJson({
		type: 'request',
		id: 1,
		command,
		data: ''
	});

	return await readJsonResponse();
}

export async function uploadFile(
	file: File,
	onProgress?: (percentage: number) => void
): Promise<any> {
	if (!isConnected() || !writer)
		throw new Error('Not connected');

	if (!file.name.toLowerCase().endsWith('.mp3'))
		throw new Error('Only MP3 files are supported');

	if (file.size === 0)
		throw new Error('Cannot upload an empty file');

	// Send upload request.
	await sendJson({
		type: 'request',
		id: 1,
		command: 'put',
		data: file.name
	});

	// Send file size.
	await writer.write(
		encoder.encode(`${file.size}\n`)
	);

	// Read file contents.
	const data = new Uint8Array(await file.arrayBuffer());

	// Transfer file in chunks.
	for (let offset = 0; offset < data.length; offset += CHUNK_SIZE) {
		const chunk = data.subarray(
			offset,
			Math.min(offset + CHUNK_SIZE, data.length)
		);

		await writer.write(chunk);

		// Wait for ESP32 acknowledgement.
		const ack = await readLine();

		if (ack !== 'ACK') {
			throw new Error(
				`File transfer failed at byte ${offset}: ${ack || 'No acknowledgement'}`
			);
		}

		const percentage = Math.min(
			100,
			Math.round(((offset + chunk.length) / file.size) * 100)
		);

		onProgress?.(percentage);
	}

	// Read final JSON response.
	return await readJsonResponse();
}
