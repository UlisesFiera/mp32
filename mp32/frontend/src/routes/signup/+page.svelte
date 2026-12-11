<script lang="ts">
    import { goto } from '$app/navigation';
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
            name: String(data.get('name') ?? ''),
            username: String(data.get('username') ?? ''),
            email: String(data.get('email') ?? ''),
            password: String(data.get('password') ?? ''),
        });

        const res = await fetch('/api/users', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body,
        });

        if (res.status === 201) {
            await goto('/login');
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
				<legend>Sign up</legend>

				<label class="gap-1 flex flex-col text-xs" for="name">
					<span>Name</span>
					<Input id="name" name="name" type="text" autocomplete="name" required/>
				</label>

				<label class="gap-1 flex flex-col text-xs" for="username">
					<span>User</span>
					<Input id="username" name="username" type="text" autocomplete="username" required/>
				</label>

				<label class="gap-1 flex flex-col text-xs" for="email">
					<span>Email</span>
					<Input id="email" name="email" type="email" autocomplete="email" required/>
				</label>

				<label class="gap-1 flex flex-col text-xs" for="password">
					<span>Password</span>
					<Input id="password" name="password" type="password" autocomplete="new-password" required/>
				</label>
			</fieldset>

			{#if error}
    			<p class="text-red-400 text-xs">{error}</p>
			{/if}
			
			<div class="flex items-center gap-4">
				<Button type="submit">
					<span>create account</span>
				</Button>
				<Button href="/login">
					<span>back to log-in</span>
				</Button>
			</div>
		</form>
    </Panel>
</div>
