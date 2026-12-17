<script lang="ts">
    import { onMount } from 'svelte';
    import { goto } from '$app/navigation';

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
</script>

<svelte:head><title>Enterprise | mp32</title></svelte:head>

<section class="mx-auto w-full max-w-5xl text-surface-100">
    <h1 class="text-2xl font-semibold">Enterprise</h1>
    <p class="mt-4 text-sm opacity-60">Welcome to your enterprise account.</p>
</section>
