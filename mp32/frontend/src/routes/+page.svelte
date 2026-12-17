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
        const destination = user.role === 'root'
            ? '/admin'
            : user.role === 'enterprise' ? '/enterprise' : '/home';
        await goto(destination);
    });
</script>

<svelte:head><title>Redirecting | mp32</title></svelte:head>
<p class="p-6 text-sm opacity-60">Loading your account...</p>
