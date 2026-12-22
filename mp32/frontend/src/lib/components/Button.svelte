<script lang="ts">
    import type { Snippet } from 'svelte';
    import type { HTMLAnchorAttributes, HTMLButtonAttributes } from 'svelte/elements';

    type Props = {
        children: Snippet;
        href?: string;
        target?: HTMLAnchorAttributes['target'];
        type?: 'button' | 'submit' | 'reset';
        class?: string;
        id?: string;
        disabled?: boolean;
        onclick?: HTMLButtonAttributes['onclick'];
        role?: HTMLButtonAttributes['role'];
        'aria-selected'?: boolean;
        'aria-controls'?: string;
    };

    let {
        children,
        href,
        target,
        type = 'button',
        class: className = '',
        id,
        disabled = false,
        onclick,
        role,
        'aria-selected': ariaSelected,
        'aria-controls': ariaControls,
    }: Props = $props();

    const buttonClass =
        'btn btn-md text-xs bg-surface-500 text-surface-100 \
        rounded-xs transition-colors duration-1000 ease-in-out hover:duration-100 \
        hover:text-black hover:bg-yellowbrand motion-reduce:transition-none';

    const resolvedClass = $derived(className || buttonClass);
</script>

{#if href}
    <a
        href={href}
        target={target}
        rel={target === '_blank' ? 'noopener noreferrer' : undefined}
        class={resolvedClass}
        id={id}
    >
        {@render children()}
    </a>
{:else}
    <button
        type={type}
        class={resolvedClass}
        id={id}
        disabled={disabled}
        onclick={onclick}
        role={role}
        aria-selected={ariaSelected}
        aria-controls={ariaControls}
    >
        {@render children()}
    </button>
{/if}
