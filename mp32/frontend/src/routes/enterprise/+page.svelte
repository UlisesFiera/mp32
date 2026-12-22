<script lang="ts">
    import { onMount } from 'svelte';
    import { goto } from '$app/navigation';
    import Button from '#lib/components/Button.svelte';
    import Panel from '#lib/components/Panel.svelte';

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
</script>

<svelte:head><title>Enterprise | mp32</title></svelte:head>

<div class="mx-auto w-full max-w-5xl text-surface-100">
    <Panel>
        <div class="flex w-[min(80vw,64rem)] items-start justify-between gap-4">
            <div>
                <h1 class="text-2xl font-semibold">Enterprise</h1>
                <p class="mt-4 text-sm opacity-60">Welcome to your enterprise account.</p>
            </div>
            <Button onclick={handleLogout}><span>Log out</span></Button>
        </div>
    </Panel>
</div>
