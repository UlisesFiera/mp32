<script lang="ts">
    import { goto } from '$app/navigation';
    import { ArrowUpRight } from 'lucide-svelte';
    import Panel from '#lib/components/Panel.svelte';
    import Button from '#lib/components/Button.svelte';
    import Input from '#lib/components/Input.svelte';

    let error = $state('');

    async function handleSubmit(e: SubmitEvent) {
        e.preventDefault();
        error = '';

        const form = e.currentTarget as HTMLFormElement;
        const data = new FormData(form);
        const body = JSON.stringify({
            username: String(data.get('username') ?? ''),
            password: String(data.get('password') ?? ''),
        });

        const res = await fetch('/api/login', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body,
        });

        if (res.status === 200) {
            const user = await res.json() as { role: string };
            const destination = user.role === 'root'
                ? '/admin'
                : user.role === 'enterprise' ? '/enterprise' : '/home';
            await goto(destination);
            return;
        }

        const payload = await res.json();
        error = payload?.error?.message ?? `Error ${res.status}`;
    }
</script>

<div class="min-h-screen flex items-center justify-center">
    <Panel>
        <form class="w-64 space-y-4" onsubmit={handleSubmit}>
            <fieldset class="space-y-2 text-surface-100">
                <legend>Login</legend>

                <label class="gap-1 flex flex-col text-xs" for="username">
					<span>User</span>
					<Input id="username" name="username" type="text" autocomplete="username" required/>
				</label>

                <label class="gap-1 flex flex-col text-xs" for="password">
                    <span>Password</span>
                    <Input id="password" name="password" type="password" autocomplete="current-password" required/>
                </label>
            </fieldset>

            {#if error}
                <p class="text-red-400 text-xs">{error}</p>
            {/if}

            <div class="flex items-center gap-4">
                <Button type="submit">
                    <span>log-in</span>
                </Button>
                <Button href="/signup">
                    <span>sign-up</span>
                    <ArrowUpRight size={16} />
                </Button>
            </div>
        </form>
    </Panel>
</div>
