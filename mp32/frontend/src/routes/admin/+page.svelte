<script lang="ts">
    import { onMount } from 'svelte';
    import { goto } from '$app/navigation';
    import Button from '#lib/components/Button.svelte';
    import Input from '#lib/components/Input.svelte';
    import Panel from '#lib/components/Panel.svelte';

    type UserRole = 'user' | 'enterprise' | 'root';
    type RolePanel = { role: UserRole; title: string };
    type UserRecord = {
        id: number;
        name: string;
        username: string;
        email: string;
        role: UserRole;
        created_at: string;
    };

    const panels: RolePanel[] = [
        { role: 'user', title: 'Normal user' },
        { role: 'enterprise', title: 'Enterprise user' },
        { role: 'root', title: 'Root user' },
    ];

    let errors = $state<Record<UserRole, string>>({ user: '', enterprise: '', root: '' });
    let successes = $state<Record<UserRole, string>>({ user: '', enterprise: '', root: '' });
    let submittingRole = $state<UserRole | null>(null);
    let activeRole = $state<UserRole>('user');
    let searchName = $state('');
    let users = $state<UserRecord[]>([]);
    let usersLoading = $state(false);
    let usersError = $state('');
    let deletingUserID = $state<number | null>(null);

    onMount(async () => {
        const res = await fetch('/api/auth');
        if (res.status !== 200) {
            await goto('/login');
            return;
        }

        const currentUser = await res.json() as { role: string };
        if (currentUser.role !== 'root') {
            await goto(currentUser.role === 'enterprise' ? '/enterprise' : '/home');
            return;
        }

        await loadUsers();
    });

    async function loadUsers() {
        usersLoading = true;
        usersError = '';

        try {
            const params = new URLSearchParams({
                role: activeRole,
                q: searchName.trim(),
            });
            const res = await fetch(`/api/admin/users?${params}`);
            if (!res.ok) {
                const payload = await res.json() as { error?: { message?: string } };
                throw new Error(payload.error?.message ?? `Request failed (${res.status})`);
            }

            const data = await res.json() as { users: UserRecord[] };
            users = data.users;
        } catch (err) {
            console.error('Admin user list failed:', err);
            usersError = err instanceof Error ? err.message : 'Could not load users.';
        } finally {
            usersLoading = false;
        }
    }

    async function selectRole(role: UserRole) {
        activeRole = role;
        await loadUsers();
    }

    async function handleSearch(event: SubmitEvent) {
        event.preventDefault();
        await loadUsers();
    }

    async function handleLogout() {
        await fetch('/api/logout', { method: 'POST' });
        await goto('/login');
    }

    async function deleteUser(user: UserRecord) {
        if (deletingUserID !== null) return;
        if (!window.confirm(`Delete ${user.name} (@${user.username})? This cannot be undone.`)) return;

        deletingUserID = user.id;
        usersError = '';
        try {
            const res = await fetch(`/api/admin/users/${user.id}`, { method: 'DELETE' });
            if (!res.ok) {
                const payload = await res.json() as { error?: { message?: string } };
                throw new Error(payload.error?.message ?? `Request failed (${res.status})`);
            }

            users = users.filter((listedUser) => listedUser.id !== user.id);
        } catch (err) {
            console.error('Admin user deletion failed:', err);
            usersError = err instanceof Error ? err.message : 'Could not delete user.';
        } finally {
            deletingUserID = null;
        }
    }

    async function handleSubmit(event: SubmitEvent, panel: RolePanel) {
        event.preventDefault();
        if (submittingRole !== null) return;

        const form = event.currentTarget as HTMLFormElement;
        const data = new FormData(form);
        errors[panel.role] = '';
        successes[panel.role] = '';
        submittingRole = panel.role;

        try {
            const res = await fetch('/api/admin/users', {
                method: 'POST',
                headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({
                    name: String(data.get('name') ?? ''),
                    username: String(data.get('username') ?? ''),
                    email: String(data.get('email') ?? ''),
                    password: String(data.get('password') ?? ''),
                    role: panel.role,
                }),
            });

            if (!res.ok) {
                const payload = await res.json() as { error?: { message?: string } };
                throw new Error(payload.error?.message ?? `Request failed (${res.status})`);
            }

            successes[panel.role] = `${panel.title} created successfully.`;
            form.reset();
            if (activeRole === panel.role) {
                await loadUsers();
            }
        } catch (err) {
            console.error('Admin user creation failed:', err);
            errors[panel.role] = err instanceof Error ? err.message : 'Could not create user.';
        } finally {
            submittingRole = null;
        }
    }
</script>

<svelte:head><title>Admin | mp32</title></svelte:head>

<section class="mx-auto w-full max-w-6xl text-surface-100">
    <Panel>
        <div class="flex w-[min(80vw,64rem)] items-center justify-between gap-4">
            <h1 class="text-2xl font-semibold">Admin</h1>
            <Button onclick={handleLogout}><span>Log out</span></Button>
        </div>
    </Panel>
    <h2 class="mt-6 text-lg font-medium">Create users</h2>

    <div class="mt-4 flex flex-wrap items-start gap-4">
        {#each panels as panel (panel.role)}
            <Panel>
                <form class="w-72 space-y-4" onsubmit={(event) => handleSubmit(event, panel)}>
                    <fieldset class="space-y-3">
                        <legend class="text-base font-medium">{panel.title}</legend>

                        <label class="gap-1 flex flex-col text-xs" for={`name-${panel.role}`}>
                            <span>Name</span>
                            <Input id={`name-${panel.role}`} name="name" type="text" autocomplete="name" required />
                        </label>

                        <label class="gap-1 flex flex-col text-xs" for={`username-${panel.role}`}>
                            <span>Username</span>
                            <Input id={`username-${panel.role}`} name="username" type="text" autocomplete="username" required />
                        </label>

                        <label class="gap-1 flex flex-col text-xs" for={`email-${panel.role}`}>
                            <span>Email</span>
                            <Input id={`email-${panel.role}`} name="email" type="email" autocomplete="email" required />
                        </label>

                        <label class="gap-1 flex flex-col text-xs" for={`password-${panel.role}`}>
                            <span>Password</span>
                            <Input id={`password-${panel.role}`} name="password" type="password" autocomplete="new-password" required />
                        </label>
                        <p class="text-xs opacity-60">Password must be at least 8 characters.</p>
                    </fieldset>

                    <div class="h-12 overflow-y-auto" aria-live="polite">
                        {#if errors[panel.role]}
                            <p class="text-xs text-red-400" role="alert">{errors[panel.role]}</p>
                        {:else if successes[panel.role]}
                            <p class="text-xs text-green-400" role="status">{successes[panel.role]}</p>
                        {/if}
                    </div>

                    <Button type="submit">
                        <span>Create user</span>
                    </Button>
                </form>
            </Panel>
        {/each}
    </div>

    <Panel>
        <div class="w-[min(80vw,64rem)] space-y-4">
            <h2 class="text-lg font-medium">Users database</h2>

            <div class="flex flex-wrap gap-2" role="tablist" aria-label="User roles">
                {#each panels as panel (panel.role)}
                    <Button
                        id={`tab-${panel.role}`}
                        type="button"
                        role="tab"
                        aria-selected={activeRole === panel.role}
                        aria-controls="users-panel"
                        class={`rounded-xs px-4 py-2 text-sm ${
                            activeRole === panel.role
                                ? 'bg-yellowbrand text-black'
                                : 'bg-surface-500 text-surface-100'
                        }`}
                        onclick={() => selectRole(panel.role)}>
                        {panel.title}
                    </Button>
                {/each}
            </div>

            <form class="flex flex-wrap items-end gap-3" onsubmit={handleSearch}>
                <label class="flex flex-col gap-1 text-xs" for="user-search">
                    <span>Filter by name</span>
                    <input
                        id="user-search"
                        class="input rounded-xs bg-surface-500 text-xs"
                        type="search"
                        bind:value={searchName}
                        placeholder="Enter a name"
                    />
                </label>
                <Button type="submit"><span>Search</span></Button>
            </form>

            <div id="users-panel" role="tabpanel" aria-labelledby={`tab-${activeRole}`}>
                {#if usersError}
                    <p class="text-sm text-red-400" role="alert">{usersError}</p>
                {:else if usersLoading}
                    <p class="text-sm opacity-60">Loading users...</p>
                {:else}
                    <div class="max-h-96 overflow-y-auto rounded-xs border border-white/20">
                        <table class="w-full border-collapse text-left text-xs">
                            <thead class="sticky top-0 bg-surface-700">
                                <tr>
                                    <th class="p-3">ID</th>
                                    <th class="p-3">Name</th>
                                    <th class="p-3">Username</th>
                                    <th class="p-3">Email</th>
                                    <th class="p-3">Role</th>
                                    <th class="p-3">Created</th>
                                    <th class="p-3">Actions</th>
                                </tr>
                            </thead>
                            <tbody>
                                {#each users as user (user.id)}
                                    <tr class="border-t border-white/10">
                                        <td class="p-3">{user.id}</td>
                                        <td class="p-3">{user.name}</td>
                                        <td class="p-3">{user.username}</td>
                                        <td class="p-3">{user.email}</td>
                                        <td class="p-3">{user.role}</td>
                                        <td class="p-3">{new Date(user.created_at).toLocaleString()}</td>
                                        <td class="p-3">
                                            <Button
                                                type="button"
                                                class="rounded-xs bg-red-700 px-3 py-1 text-surface-100 disabled:opacity-50"
                                                disabled={deletingUserID !== null}
                                                onclick={() => deleteUser(user)}>
                                                {deletingUserID === user.id ? 'Deleting...' : 'Delete'}
                                            </Button>
                                        </td>
                                    </tr>
                                {:else}
                                    <tr>
                                        <td class="p-3 opacity-60" colspan="7">No users found.</td>
                                    </tr>
                                {/each}
                            </tbody>
                        </table>
                    </div>
                {/if}
            </div>
        </div>
    </Panel>
</section>
