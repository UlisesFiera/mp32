<script lang="ts">
    import './layout.css';
    import favicon from '#lib/assets/favicon.svg';
    import DotField from '#lib/components/svelte-bits/DotField.svelte';
    import type { LayoutProps } from './$types';

    let { children }: LayoutProps = $props();
</script>

<svelte:head>
    <link rel="icon" href={favicon} />
</svelte:head>

<div class="relative min-h-screen overflow-hidden ">
    <div class="relative z-10">
        {@render children()}
    </div>
</div>