<script lang="ts">
    import { onMount } from 'svelte';

    type Song = {
        id: number;
        title: string;
        track_n: number;
        duration: number;
    };

    type Album = {
        id: number;
        title: string;
        creator: string;
        cover: string | null;
        songs: Song[];
    };

    let albums = $state<Album[]>([]);
    let loading = $state(true);
    let error = $state('');

    onMount(async () => {
        const res = await fetch('/api/collection');
        if (res.status !== 200) {
            error = `Error ${res.status}`;
            loading = false;
            return;
        }

        const data = (await res.json()) as { albums: Album[] };
        albums = data.albums ?? [];
        loading = false;
    });

    // Seconds to mm:ss, so the template stays free of arithmetic.
    function formatDuration(total: number): string {
        const minutes = Math.floor(total / 60);
        const seconds = total % 60;

        return `${minutes}:${String(seconds).padStart(2, '0')}`;
    }
</script>

<svelte:head><title>Collection | mp32</title></svelte:head>

<section class="mx-auto w-full max-w-5xl">
    <h1 class="text-2xl font-semibold">Collection</h1>

    {#if loading}
        <p class="mt-4 text-sm opacity-60">Loading...</p>
    {:else if error}
        <p class="mt-4 text-sm text-red-400">{error}</p>
    {:else if albums.length === 0}
        <p class="mt-4 text-sm opacity-60">No albums yet.</p>
    {:else}
        <ul class="mt-6 space-y-8">
            {#each albums as album (album.id)}
                <li>
                    <h2 class="text-lg font-medium">{album.title}</h2>
                    <p class="text-xs opacity-60">{album.creator}</p>

                    <ol class="mt-2 space-y-1 border-l border-white/10 pl-3">
                        {#each album.songs as song (song.id)}
                            <li class="flex items-baseline justify-between gap-4 text-sm">
                                <span class="truncate">{song.track_n}. {song.title}</span>
                                <span class="shrink-0 text-xs opacity-60">
                                    {formatDuration(song.duration)}
                                </span>
                            </li>
                        {/each}
                    </ol>
                </li>
            {/each}
        </ul>
    {/if}
</section>