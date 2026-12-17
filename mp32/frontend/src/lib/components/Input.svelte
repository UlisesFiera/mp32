<script lang="ts">
    import type { HTMLInputAttributes } from 'svelte/elements';
    let {
        id = '',
        type = '',
        autocomplete = 'off',
        name = '',
        required = false,
    }: {
        id?: string;
        type?: string;
        autocomplete?: HTMLInputAttributes['autocomplete'];
        name?: string;
        required?: boolean;
    } = $props();
</script>

<input
    class="input text-xs rounded-xs bg-surface-500 ring-0"
    id={id}
    type={type}
    autocomplete={autocomplete}
    name={name}
    required={required}
>